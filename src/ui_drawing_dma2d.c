/*
 * C
 *
 * Copyright 2019-2026 MicroEJ Corp.
 * Use of this source code is governed by a BSD-style license that can be found with this software.
 * Build: 7E4D1F7C
 */

/*
 * @file
 * @brief Implementation of a set of ui_drawing.h drawing functions (MicroUI library). These are
 * implementations over the STM32 DMA2D (ChromART) and the destination buffer format is the format
 * specified in the VEE port. When the drawing cannot be performed by the GPU, the software
 * implementation is used insted.
 *
 * @author MicroEJ Developer Team
 * @version 8.1.1
 */

// MISRA C:2012 rule 8.6 deviation: this file overrides weak default implementations of another Abstraction Layer
// with strong definitions, and its own weak functions are default implementations that the BSP can override. The
// linker keeps the strong definition, and it refuses two strong definitions.
// cppcheck-suppress-file [misra-c2012-8.6] weak default implementation and strong override

// --------------------------------------------------------------------------------
// Includes
// --------------------------------------------------------------------------------

#include <assert.h>

#include "ui_drawing_dma2d.h"
#include "ui_drawing_soft.h"
#include "ui_image_drawing.h"
#include "ui_display_brs.h"
#include "bsp_util.h"

// check the MicroUI Abstraction Layer version
#include "ui_version.h"
#include "ui_dma2d_version.h"

// --------------------------------------------------------------------------------
// Defines
// --------------------------------------------------------------------------------

#if !defined(MICROUI_ABSTRACTION_LAYER_VERSION) || !defined(MINIMUM_MICROUI_ABSTRACTION_LAYER_VERSION) \
	|| (MICROUI_ABSTRACTION_LAYER_VERSION < MINIMUM_MICROUI_ABSTRACTION_LAYER_VERSION)                 \
	|| (MICROUI_ABSTRACTION_LAYER_VERSION >= (((MINIMUM_MICROUI_ABSTRACTION_LAYER_VERSION / 10000) + 1) * 10000))
#error \
	"This Abstraction Layer requires the MicroUI Abstraction Layer range given by MINIMUM_MICROUI_ABSTRACTION_LAYER_VERSION"
#endif

/*
 * @brief Defines the DMA2D format according DRAWING_DMA2D_BPP.
 */
#if DRAWING_DMA2D_BPP == 16
#define DRAWING_DMA2D_FORMAT DMA2D_OUTPUT_RGB565
#elif DRAWING_DMA2D_BPP == 24
#define DRAWING_DMA2D_FORMAT DMA2D_OUTPUT_RGB888
#elif DRAWING_DMA2D_BPP == 32
#define DRAWING_DMA2D_FORMAT DMA2D_OUTPUT_ARGB8888
#else
#error "Define 'DRAWING_DMA2D_BPP' is required (16, 24 or 32)"
#endif

/*
 * @brief Ensures the configuration of the cache management.
 */
#ifndef DRAWING_DMA2D_CACHE_MANAGEMENT
#error "Please define the DRAWING_DMA2D_CACHE_MANAGEMENT in ui_dma2d_configuration.h"
#endif

#if DRAWING_DMA2D_CACHE_MANAGEMENT == DRAWING_DMA2D_CACHE_MANAGEMENT_ENABLED

/*
 * @brief The size in bytes of a line of the data cache that the CMSIS functions SCB_xxxDCache_by_Addr() maintain.
 *
 * Of the supported STM32 families, only the Cortex-M7 ones have this data cache.
 */
#if defined(__SCB_DCACHE_LINE_SIZE)
static const uint32_t DRAWING_DMA2D_CACHE_LINE_SIZE = (uint32_t)__SCB_DCACHE_LINE_SIZE;
#else
static const uint32_t DRAWING_DMA2D_CACHE_LINE_SIZE = 32U;
#endif

#endif // DRAWING_DMA2D_CACHE_MANAGEMENT == DRAWING_DMA2D_CACHE_MANAGEMENT_ENABLED

// --------------------------------------------------------------------------------
// Types
// --------------------------------------------------------------------------------
/*
 * @brief Function called by the DMA2D IRQ handler, once the DMA2D is marked free, after the end of DMA2D work.
 * Available values are LLUI_DISPLAY_notifyAsynchronousDrawingEnd(), the memcpy callback, the
 * restore callback, and a function that notifies nothing (blending with notify_drawing_end false).
 */
typedef void (*t_drawing_notification)(bool under_isr);

// --------------------------------------------------------------------------------
// Private fields
// --------------------------------------------------------------------------------

/*
 * @brief STM32 HAL DMA2D declaration.
 */
static DMA2D_HandleTypeDef g_hdma2d;

/*
 * @brief Next notification to call after DMA2D work.
 */
static t_drawing_notification g_callback_notification;

/*
 * @brief This boolean is set to true before launching a DMA2D action and back to
 * false during DMA2D interrupt. It allows to know if the DMA2D is running or not.
 */
static bool g_dma2d_running;

/*
 * @brief Binary semaphore used to lock a DMA2D user when DMA2D is already running.
 */
static void *g_dma2d_semaphore;

#if DRAWING_DMA2D_CACHE_MANAGEMENT == DRAWING_DMA2D_CACHE_MANAGEMENT_ENABLED

/*
 * @brief The address of the first byte that the current DMA2D transfer writes.
 */
static uint8_t *g_dma2d_dest_first;

/*
 * @brief The address that follows the last byte that the current DMA2D transfer writes.
 */
static uint8_t *g_dma2d_dest_end;

#endif // DRAWING_DMA2D_CACHE_MANAGEMENT == DRAWING_DMA2D_CACHE_MANAGEMENT_ENABLED

// --------------------------------------------------------------------------------
// Private functions
// --------------------------------------------------------------------------------

/*
 * @brief Checks the status returned by a HAL DMA2D function: asserts it is HAL_OK.
 *
 * @param[in] status: the status returned by the HAL DMA2D function
 */
static inline void _drawing_dma2d_assert_success(HAL_StatusTypeDef status) {
	assert(HAL_OK == status);
	(void)status;
}

#if DRAWING_DMA2D_CACHE_MANAGEMENT == DRAWING_DMA2D_CACHE_MANAGEMENT_ENABLED

/*
 * @brief Gives the address of the cache line that holds the given address.
 */
static inline uint32_t _drawing_dma2d_get_cache_line(const uint8_t *address) {
	// cppcheck-suppress [misra-c2012-11.4] the cache maintenance works on the address as a number
	return (uint32_t)address & ~(DRAWING_DMA2D_CACHE_LINE_SIZE - 1U);
}

/*
 * @brief Gives the size of the memory from the cache line of the first byte up to the given end (excluded).
 */
static inline int32_t _drawing_dma2d_get_cache_size(const uint8_t *first, const uint8_t *end) {
	// cppcheck-suppress [misra-c2012-11.4] the cache maintenance works on the address as a number
	uint32_t size = (uint32_t)end - _drawing_dma2d_get_cache_line(first);
	return (int32_t)size;
}

/*
 * @brief Writes to the memory the cache lines of the given memory area, so that the DMA2D reads what the CPU wrote.
 *
 * Over DRAWING_DMA2D_CACHE_BY_ADDRESS_MAX_SIZE bytes, it cleans the whole data cache instead, which costs less than
 * a clean line per line.
 */
static void _drawing_dma2d_clean(const uint8_t *first, const uint8_t *end) {
	int32_t size = _drawing_dma2d_get_cache_size(first, end);
	if (size > (int32_t)DRAWING_DMA2D_CACHE_BY_ADDRESS_MAX_SIZE) {
		SCB_CleanDCache();
	} else {
		// cppcheck-suppress [misra-c2012-11.4] the CMSIS function takes the address as a pointer
		SCB_CleanDCache_by_Addr((uint32_t *)_drawing_dma2d_get_cache_line(first), size);
	}
}

/*
 * @brief Gives the address that follows the last byte of a region of a buffer.
 *
 * Below 8 bits per pixel, the first pixel may start in the middle of its byte: the region then takes one more byte.
 *
 * @param[in] first the address of the byte that holds the first pixel of the region
 * @param[in] width the width of the region, in pixels
 * @param[in] height the height of the region, in pixels
 * @param[in] stride the stride of the buffer, in pixels
 * @param[in] bpp the number of bits per pixel of the buffer
 *
 * @return the address that follows the last byte of the region
 */
static inline uint8_t * _drawing_dma2d_get_region_end(uint8_t *first, uint32_t width, uint32_t height, uint32_t stride,
                                                      uint32_t bpp) {
	uint32_t size = (((((height - 1U) * stride) + width) * bpp) + 7U) / 8U;
	if (bpp < 8U) {
		size++;
	}
	// cppcheck-suppress [misra-c2012-18.4] the address of a pixel is the address of the buffer plus its offset
	return first + size;
}

#endif // DRAWING_DMA2D_CACHE_MANAGEMENT == DRAWING_DMA2D_CACHE_MANAGEMENT_ENABLED

/*
 * @brief Prepares the data cache for a DMA2D transfer, and keeps the destination for its end.
 *
 * The CPU may hold in its data cache some lines of the source and of the destination that it did not write to the
 * memory yet: they are written to the memory before the transfer, so that the DMA2D reads them, and so that no later
 * write of a cache line overwrites what the DMA2D writes.
 *
 * This feature is only required on STM32 CPUs that hold a data cache.
 *
 * @param[in] src_first the address of the byte that holds the first pixel that the DMA2D reads in the source, or NULL
 * when there is none
 * @param[in] src_stride the stride of the source, in pixels
 * @param[in] src_bpp the number of bits per pixel of the source
 * @param[in] dest_first the address of the byte that holds the first pixel that the DMA2D writes
 * @param[in] dest_stride the stride of the destination, in pixels
 * @param[in] width the width of the region that the DMA2D reads and writes, in pixels
 * @param[in] height the height of the region that the DMA2D reads and writes, in pixels
 */
static inline void _drawing_dma2d_prepare_cache(uint8_t *src_first, uint32_t src_stride, uint32_t src_bpp,
                                                uint8_t *dest_first, uint32_t dest_stride, uint32_t width,
                                                uint32_t height) {
#if DRAWING_DMA2D_CACHE_MANAGEMENT == DRAWING_DMA2D_CACHE_MANAGEMENT_ENABLED
	if (NULL != src_first) {
		_drawing_dma2d_clean(src_first, _drawing_dma2d_get_region_end(src_first, width, height, src_stride, src_bpp));
	}
	uint8_t *dest_end = _drawing_dma2d_get_region_end(dest_first, width, height, dest_stride, DRAWING_DMA2D_BPP);
	_drawing_dma2d_clean(dest_first, dest_end);
	g_dma2d_dest_first = dest_first;
	g_dma2d_dest_end = dest_end;
#else
	(void)src_first;
	(void)src_stride;
	(void)src_bpp;
	(void)dest_first;
	(void)dest_stride;
	(void)width;
	(void)height;
#endif
}

/*
 * @brief Drops from the data cache the lines of the destination of the DMA2D transfer that has ended.
 *
 * The DMA2D writes the memory behind the cache, and the CPU may have loaded some lines of the destination during the
 * transfer: they are dropped, so that the CPU reads what the DMA2D wrote. The lines were written to the memory before
 * the transfer (see _drawing_dma2d_prepare_cache()), and the CPU does not write the destination during the transfer, so
 * dropping them loses no write of the CPU.
 *
 * The first and the last lines of the destination may also hold some bytes that are not in the destination, and the
 * CPU may write these bytes during the transfer: these two lines are cleaned before they are dropped, so that the
 * write of the CPU is not lost.
 *
 * Over DRAWING_DMA2D_CACHE_BY_ADDRESS_MAX_SIZE bytes, it cleans and invalidates the whole data cache instead: an
 * invalidation of the whole data cache would lose the writes of the CPU that are in the cache only.
 *
 * This feature is only required on STM32 CPUs that hold a data cache.
 */
static inline void _drawing_dma2d_invalidate_cache(void) {
#if DRAWING_DMA2D_CACHE_MANAGEMENT == DRAWING_DMA2D_CACHE_MANAGEMENT_ENABLED
	int32_t size = _drawing_dma2d_get_cache_size(g_dma2d_dest_first, g_dma2d_dest_end);
	if (size > (int32_t)DRAWING_DMA2D_CACHE_BY_ADDRESS_MAX_SIZE) {
		SCB_CleanInvalidateDCache();
	} else {
		uint32_t first_line = _drawing_dma2d_get_cache_line(g_dma2d_dest_first);
		uint32_t end_line = _drawing_dma2d_get_cache_line(g_dma2d_dest_end);
		// cppcheck-suppress [misra-c2012-11.4] the cache maintenance works on the address as a number
		uint32_t end = (uint32_t)g_dma2d_dest_end;
		// cppcheck-suppress [misra-c2012-11.4] the cache maintenance works on the address as a number
		if (first_line != (uint32_t)g_dma2d_dest_first) {
			// cppcheck-suppress [misra-c2012-11.4] the CMSIS function takes the address as a pointer
			SCB_CleanInvalidateDCache_by_Addr((uint32_t *)first_line, (int32_t)DRAWING_DMA2D_CACHE_LINE_SIZE);
			first_line += DRAWING_DMA2D_CACHE_LINE_SIZE;
		}
		// the last partial line is skipped when it is the first line, which is already cleaned and invalidated above
		if ((end_line != end) && (end_line >= first_line)) {
			// cppcheck-suppress [misra-c2012-11.4] the CMSIS function takes the address as a pointer
			SCB_CleanInvalidateDCache_by_Addr((uint32_t *)end_line, (int32_t)DRAWING_DMA2D_CACHE_LINE_SIZE);
		}
		if (end_line > first_line) {
			uint32_t lines_size = end_line - first_line;
			// cppcheck-suppress [misra-c2012-11.4] the CMSIS function takes the address as a pointer
			SCB_InvalidateDCache_by_Addr((uint32_t *)first_line, (int32_t)lines_size);
		}
	}
#endif
}

/*
 * @brief Notify the DMA2D has finished previous job.
 */
static inline void _drawing_dma2d_done(void) {
	g_dma2d_running = false;
	_drawing_dma2d_invalidate_cache();
	LLUI_DISPLAY_IMPL_binarySemaphoreGive(g_dma2d_semaphore, true);
}

/*
 * @brief Adjusts the given address to target the given point.
 */
static inline uint8_t * _drawing_dma2d_adjust_address(uint8_t *address, uint32_t x, uint32_t y, uint32_t stride,
                                                      uint32_t bpp) {
	// cppcheck-suppress [misra-c2012-18.4] the address of a pixel is the address of the buffer plus its offset
	return address + ((((y * stride) + x) * bpp) / (uint32_t)8);
}

/*
 * @brief For A4 and A8 formats, alpha contains both the global alpha + wanted color.
 */
static inline void _drawing_dma2d_configure_alpha_image_data(const MICROUI_GraphicsContext *gc, jint *alphaAndColor) {
	// for A4 and A8 formats, alphaAndColor is both the global alpha + wanted color
	*(alphaAndColor) <<= 24;
	*(alphaAndColor) |= (gc->foreground_color & 0xffffff);
}

/*
 * @brief Tells is the image to draw in the graphics context is compatible with the DMA2D.
 *
 * The image is compatible with the DMA2D when its format is supported by the DMA2D.
 * Note for the A4 format: the odd left and right bands are drawn in sofware.
 *
 * @param[in] gc: the destination
 * @param[in] image: the source
 * @param[in] x_src: the source's region X coordinate
 * @param[in] y_src: the source's region Y coordinate
 * @param[in] width: the width of the region to draw
 * @param[in] height: the width of the region to draw
 * @param[in] x_dest: the destination X coordinate
 * @param[in] y_dest: the destination Y coordinate
 * @param[in] alpha: a point on the opacity to apply.
 * @param[out] dma2d_blending_data: the data to configure the DMA2D registers
 *
 * @return true if the source is compatible with the DMA2D
 */
static bool _drawing_dma2d_is_image_compatible_with_dma2d(MICROUI_GraphicsContext *gc, MICROUI_Image *image, jint x_src,
                                                          jint y_src, jint width, jint height, jint x_dest, jint y_dest,
                                                          jint alpha, DRAWING_DMA2D_blending_t *dma2d_blending_data) {
	bool is_dma2d_compatible = true;
	jint data_width = width;
	jint data_x_src = x_src;
	jint data_x_dest = x_dest;

	switch (image->format) {
	case MICROUI_IMAGE_FORMAT_RGB565:
		dma2d_blending_data->src_dma2d_format = DMA2D_INPUT_RGB565;
		dma2d_blending_data->src_bpp = 16;
		break;

	case MICROUI_IMAGE_FORMAT_ARGB8888:
		dma2d_blending_data->src_dma2d_format = DMA2D_INPUT_ARGB8888;
		dma2d_blending_data->src_bpp = 32;
		break;

	case MICROUI_IMAGE_FORMAT_RGB888:
		dma2d_blending_data->src_dma2d_format = DMA2D_INPUT_RGB888;
		dma2d_blending_data->src_bpp = 24;
		break;

	case MICROUI_IMAGE_FORMAT_ARGB1555:
		dma2d_blending_data->src_dma2d_format = DMA2D_INPUT_ARGB1555;
		dma2d_blending_data->src_bpp = 16;
		break;

	case MICROUI_IMAGE_FORMAT_ARGB4444:
		dma2d_blending_data->src_dma2d_format = DMA2D_INPUT_ARGB4444;
		dma2d_blending_data->src_bpp = 16;
		break;

	case MICROUI_IMAGE_FORMAT_A4:
	{
		// check DMA2D limitations: first and last vertical lines addresses must be aligned on 8 bits

		jint xAlign = data_x_src & 1;
		jint wAlign = data_width & 1;

		if (xAlign == 0) {
			if (wAlign != 0) {
				// hard cannot draw last vertical line
				--data_width;
				(void)UI_DRAWING_SOFT_drawImage(gc, image, data_x_src + data_width, y_src, 1, height,
				                                data_x_dest + data_width, y_dest, alpha);
			}
			// else: easy case: first and last vertical lines are aligned on 8 bits
		} else {
			if (wAlign == 0) {
				// worst case: hard cannot draw first and last vertical lines

				// first line
				(void)UI_DRAWING_SOFT_drawImage(gc, image, data_x_src, y_src, 1, height, data_x_dest, y_dest, alpha);

				// last line
				--data_width;
				(void)UI_DRAWING_SOFT_drawImage(gc, image, data_x_src + data_width, y_src, 1, height,
				                                data_x_dest + data_width, y_dest, alpha);

				++data_x_src;
				++data_x_dest;
				--data_width;
			} else {
				// cannot draw first vertical line
				(void)UI_DRAWING_SOFT_drawImage(gc, image, data_x_src, y_src, 1, height, data_x_dest, y_dest, alpha);
				++data_x_src;
				++data_x_dest;
				--data_width;
			}
		}

		_drawing_dma2d_configure_alpha_image_data(gc, &alpha);
		dma2d_blending_data->src_dma2d_format = DMA2D_INPUT_A4;
		dma2d_blending_data->src_bpp = 4;
		break;
	}

	case MICROUI_IMAGE_FORMAT_A8:
		_drawing_dma2d_configure_alpha_image_data(gc, &alpha);
		dma2d_blending_data->src_dma2d_format = DMA2D_INPUT_A8;
		dma2d_blending_data->src_bpp = 8;
		break;

	default:
		// unsupported image format
		is_dma2d_compatible = false;
		break;
	}

	if (is_dma2d_compatible) {
		MICROUI_Image *dest = &gc->image;
		dma2d_blending_data->src_address = LLUI_DISPLAY_getBufferAddress(image);
		dma2d_blending_data->dest_address = LLUI_DISPLAY_getBufferAddress(dest);
		dma2d_blending_data->src_stride = LLUI_DISPLAY_getStrideInPixels(image);
		dma2d_blending_data->dest_stride = LLUI_DISPLAY_getStrideInPixels(dest);
		dma2d_blending_data->dest_width = dest->width;
		dma2d_blending_data->dest_height = dest->height;
		dma2d_blending_data->x_src = data_x_src;
		dma2d_blending_data->y_src = y_src;
		dma2d_blending_data->width = data_width;
		dma2d_blending_data->height = height;
		dma2d_blending_data->x_dest = data_x_dest;
		dma2d_blending_data->y_dest = y_dest;
		dma2d_blending_data->alpha = alpha;
		dma2d_blending_data->copy = (0xff == alpha) && !LLUI_DISPLAY_isTransparent(image);
	}

	return is_dma2d_compatible;
}

/*
 * @brief Notifies nobody: the end of a transfer that does not end a drawing only marks the DMA2D free, which the
 * interrupt handler does before it calls the notification.
 *
 * @param[in] under_isr true when this function is called under an interrupt context.
 */
static void _drawing_dma2d_no_notification(bool under_isr) {
	(void)under_isr;
}

/*
 * @brief Draws a region of an image at another position.
 *
 * This function draws block per block to prevent the overlapping in X.
 *
 * @param[in] dma2d_blending_data the blending configuration
 */
static void _drawing_dma2d_overlap_horizontal(DRAWING_DMA2D_blending_t *dma2d_blending_data) {
	// retrieve band's width
	jint width = dma2d_blending_data->width;
	dma2d_blending_data->width = dma2d_blending_data->x_dest - dma2d_blending_data->x_src;
	UI_DRAWING_DMA2D_configure_blending(dma2d_blending_data, true);

	// go to x + band width
	dma2d_blending_data->x_src += width;
	dma2d_blending_data->x_dest = dma2d_blending_data->x_src + dma2d_blending_data->width;

	while (width > 0) {
		// adjust band's width
		if (width < dma2d_blending_data->width) {
			dma2d_blending_data->width = width;
			UI_DRAWING_DMA2D_configure_blending(dma2d_blending_data, true);
		}

		// adjust src & dest positions
		dma2d_blending_data->x_src -= dma2d_blending_data->width;
		dma2d_blending_data->x_dest -= dma2d_blending_data->width;

		UI_DRAWING_DMA2D_wait();
		UI_DRAWING_DMA2D_start_blending(dma2d_blending_data);

		width -= dma2d_blending_data->width;
	}
}

/*
 * @brief Draws a region of an image at another position.
 *
 * This function draws block per block to prevent the overlapping in Y.
 *
 * @param[in] dma2d_blending_data the blending configuration
 */
static void _drawing_dma2d_overlap_vertical(DRAWING_DMA2D_blending_t *dma2d_blending_data) {
	// retrieve band's height
	jint height = dma2d_blending_data->height;
	dma2d_blending_data->height = dma2d_blending_data->y_dest - dma2d_blending_data->y_src;
	UI_DRAWING_DMA2D_configure_blending(dma2d_blending_data, true);

	// go to x + band height
	dma2d_blending_data->y_src += height;
	dma2d_blending_data->y_dest = dma2d_blending_data->y_src + dma2d_blending_data->height;

	while (height > 0) {
		// adjust band's height
		if (height < dma2d_blending_data->height) {
			dma2d_blending_data->height = height;
			// no need to configure again the DMA2D
		}

		// adjust src & dest positions
		dma2d_blending_data->y_src -= dma2d_blending_data->height;
		dma2d_blending_data->y_dest -= dma2d_blending_data->height;

		UI_DRAWING_DMA2D_wait();
		UI_DRAWING_DMA2D_start_blending(dma2d_blending_data);

		height -= dma2d_blending_data->height;
	}
}

static DRAWING_Status _draw_region_overlap(MICROUI_GraphicsContext *gc, MICROUI_Image *img, jint x_src, jint y_src,
                                           jint width, jint height, jint x_dest, jint y_dest, jint alpha) {
	DRAWING_Status ret = DRAWING_DONE;
	DRAWING_DMA2D_blending_t dma2d_blending_data;

	if (_drawing_dma2d_is_image_compatible_with_dma2d(gc, img, x_src, y_src, width, height, x_dest, y_dest,
	                                                  alpha, &dma2d_blending_data)) {
		// use several times the DMA2D

		if (LLUI_DISPLAY_regionsOverlap(gc, img, dma2d_blending_data.x_src, dma2d_blending_data.y_src,
		                                dma2d_blending_data.width, dma2d_blending_data.height,
		                                dma2d_blending_data.x_dest, dma2d_blending_data.y_dest)) {
			// the source is the destination image and the regions overlap: cut the drawing into bands
			// of several widths when the destination is on the same rows, otherwise of several heights
			if (dma2d_blending_data.y_dest == dma2d_blending_data.y_src) {
				_drawing_dma2d_overlap_horizontal(&dma2d_blending_data);
			} else {
				_drawing_dma2d_overlap_vertical(&dma2d_blending_data);
			}
		} else {
			// draw in one shot: no overlap, or a source in another buffer
			UI_DRAWING_DMA2D_configure_blending(&dma2d_blending_data, true);
			UI_DRAWING_DMA2D_start_blending(&dma2d_blending_data);
		}
		ret = DRAWING_RUNNING;
	}
	// else: drawing is not running: returns "DONE" which means "nothing has been drawn"

	return ret;
}

static void _drawing_dma2d_restore_callback(bool from_isr) {
	// notify memcpy's caller
	UI_DRAWING_DMA2D_memcpy_callback(from_isr);
	// unlock the MicroUI Graphics Engine
	LLUI_DISPLAY_notifyAsynchronousDrawingEnd(from_isr);
}

// --------------------------------------------------------------------------------
// Interrupt functions
// --------------------------------------------------------------------------------

// See the header file for the function documentation
void UI_DRAWING_DMA2D_IRQHandler(void) {
	// notify STM32 HAL
	HAL_DMA2D_IRQHandler(&g_hdma2d);

	// notify DMA2D users
	_drawing_dma2d_done();

	// notify graphical engine
	g_callback_notification(true);
}

// --------------------------------------------------------------------------------
// Public functions
// --------------------------------------------------------------------------------

// See the header file for the function documentation
void UI_DRAWING_DMA2D_initialize(void *binary_semaphore_handle) {
	// configure globals
	g_dma2d_running = false;
	g_dma2d_semaphore = binary_semaphore_handle;

	// configure DMA2D IRQ handler
	HAL_NVIC_SetPriority(DMA2D_IRQn, 5, 3);
	HAL_NVIC_EnableIRQ(DMA2D_IRQn);

	// configure DMA2D
	g_hdma2d.Init.ColorMode = DRAWING_DMA2D_FORMAT;
	g_hdma2d.Instance = DMA2D;

	// initialize the DMA2D once: each drawing then sets only its mode and its layers
	_drawing_dma2d_assert_success(HAL_DMA2D_Init(&g_hdma2d));
}

// See the header file for the function documentation
void UI_DRAWING_DMA2D_configure_memcpy(uint8_t *srcAddr, uint8_t *destAddr, uint32_t xmin, uint32_t ymin, uint32_t xmax,
                                       uint32_t ymax, uint32_t stride, DRAWING_DMA2D_memcpy *memcpy_data) {
	UI_DRAWING_DMA2D_wait();

	uint32_t width = (xmax - xmin + (uint32_t)1);
	uint32_t height = (ymax - ymin + (uint32_t)1);

	// configure foreground
	g_hdma2d.LayerCfg[1].InputOffset = stride - width;
	g_hdma2d.LayerCfg[1].InputColorMode = DRAWING_DMA2D_FORMAT;
	_drawing_dma2d_assert_success(HAL_DMA2D_ConfigLayer(&g_hdma2d, 1));

	// configure DMA2D
	g_hdma2d.Init.Mode = DMA2D_M2M;
	g_hdma2d.Init.OutputOffset = stride - width;
	_drawing_dma2d_assert_success(HAL_DMA2D_Init(&g_hdma2d));

	// configure given structure (to give later to DRAWING_DMA2D_start_memcpy())
	memcpy_data->src_address = _drawing_dma2d_adjust_address(srcAddr, xmin, ymin, stride, DRAWING_DMA2D_BPP);
	memcpy_data->dest_address = _drawing_dma2d_adjust_address(destAddr, xmin, ymin, stride, DRAWING_DMA2D_BPP);
	memcpy_data->width = width;
	memcpy_data->height = height;
	memcpy_data->stride = stride;

	// configure environment
	g_callback_notification = &UI_DRAWING_DMA2D_memcpy_callback; // default callback
	g_dma2d_running = true;
}

// See the header file for the function documentation
void UI_DRAWING_DMA2D_start_memcpy(DRAWING_DMA2D_memcpy *memcpy_data) {
	_drawing_dma2d_prepare_cache(memcpy_data->src_address, memcpy_data->stride, DRAWING_DMA2D_BPP,
	                             memcpy_data->dest_address, memcpy_data->stride, memcpy_data->width,
	                             memcpy_data->height);
	_drawing_dma2d_assert_success(HAL_DMA2D_Start_IT(
									  &g_hdma2d,
									  // cppcheck-suppress [misra-c2012-11.4] the DMA2D HAL takes addresses as integers
									  (uint32_t)(memcpy_data->src_address),
									  // cppcheck-suppress [misra-c2012-11.4] the DMA2D HAL takes addresses as integers
									  (uint32_t)(memcpy_data->dest_address),
									  memcpy_data->width,
									  memcpy_data->height
									  ));
}

// See the header file for the function documentation
BSP_DECLARE_WEAK_FCNT void UI_DRAWING_DMA2D_memcpy_callback(bool from_isr) {
	// does nothing by default (see header file)
	(void)from_isr;
}

// See the header file for the function documentation
void UI_DRAWING_DMA2D_wait(void) {
	while (g_dma2d_running) {
		LLUI_DISPLAY_IMPL_binarySemaphoreTake(g_dma2d_semaphore);
	}
}

// See the header file for the function documentation
void UI_DRAWING_DMA2D_configure_blending(const DRAWING_DMA2D_blending_t *blending, bool notify_drawing_end) {
	UI_DRAWING_DMA2D_wait();

	if (!blending->copy) {
		// configure background
		g_hdma2d.LayerCfg[0].InputOffset = blending->dest_stride - (uint32_t)blending->width;
		g_hdma2d.LayerCfg[0].InputColorMode = DRAWING_DMA2D_FORMAT;
		g_hdma2d.LayerCfg[0].AlphaMode = DMA2D_NO_MODIF_ALPHA;
		g_hdma2d.LayerCfg[0].InputAlpha = 255;
		_drawing_dma2d_assert_success(HAL_DMA2D_ConfigLayer(&g_hdma2d, 0));
	}

	// configure foreground
	g_hdma2d.LayerCfg[1].InputOffset = blending->src_stride - (uint32_t)blending->width;
	g_hdma2d.LayerCfg[1].InputColorMode = blending->src_dma2d_format;
	g_hdma2d.LayerCfg[1].AlphaMode = DMA2D_COMBINE_ALPHA;
	g_hdma2d.LayerCfg[1].InputAlpha = blending->alpha;
	_drawing_dma2d_assert_success(HAL_DMA2D_ConfigLayer(&g_hdma2d, 1));

	// configure DMA2D: an opaque image at full opacity replaces the destination, so it is copied (with a format
	// conversion) instead of blended
	g_hdma2d.Init.Mode = (blending->copy) ? DMA2D_M2M_PFC : DMA2D_M2M_BLEND;
	g_hdma2d.Init.OutputOffset = blending->dest_stride - (uint32_t)blending->width;
	_drawing_dma2d_assert_success(HAL_DMA2D_Init(&g_hdma2d));

	// configure environment: the end of the transfer always marks the DMA2D free (see _drawing_dma2d_done())
	if (notify_drawing_end) {
		g_callback_notification = &LLUI_DISPLAY_notifyAsynchronousDrawingEnd;
	} else {
		g_callback_notification = &_drawing_dma2d_no_notification;
	}
}

// See the header file for the function documentation
void UI_DRAWING_DMA2D_start_blending(const DRAWING_DMA2D_blending_t *blending) {
	uint8_t *srcAddr = _drawing_dma2d_adjust_address(blending->src_address, blending->x_src, blending->y_src,
	                                                 blending->src_stride, blending->src_bpp);
	uint8_t *destAddr = _drawing_dma2d_adjust_address(blending->dest_address, blending->x_dest, blending->y_dest,
	                                                  blending->dest_stride, DRAWING_DMA2D_BPP);
	_drawing_dma2d_prepare_cache(srcAddr, blending->src_stride, blending->src_bpp, destAddr, blending->dest_stride,
	                             (uint32_t)blending->width, (uint32_t)blending->height);
	g_dma2d_running = true;

	if (blending->copy) {
		// cppcheck-suppress [misra-c2012-11.4] the DMA2D HAL takes addresses as integers
		_drawing_dma2d_assert_success(HAL_DMA2D_Start_IT(&g_hdma2d, (uint32_t)srcAddr, (uint32_t)destAddr,
		                                                 blending->width, blending->height));
	} else {
		// cppcheck-suppress [misra-c2012-11.4] the DMA2D HAL takes addresses as integers
		uint32_t dest_address = (uint32_t)destAddr;
		// cppcheck-suppress [misra-c2012-11.4] the DMA2D HAL takes addresses as integers
		_drawing_dma2d_assert_success(HAL_DMA2D_BlendingStart_IT(&g_hdma2d, (uint32_t)srcAddr, dest_address,
		                                                         dest_address, blending->width, blending->height));
	}
}

// --------------------------------------------------------------------------------
// ui_display_brs.h functions
// --------------------------------------------------------------------------------

// See the header file for the function documentation
// cppcheck-suppress [constParameterPointer] the signature is the one of ui_display_brs.h
DRAWING_Status UI_DISPLAY_BRS_restore(MICROUI_GraphicsContext *gc, MICROUI_Image *old_back_buffer, ui_rect_t *rect) {
	DRAWING_DMA2D_memcpy memcpy_data;
	UI_DRAWING_DMA2D_configure_memcpy(LLUI_DISPLAY_getBufferAddress(old_back_buffer),
	                                  LLUI_DISPLAY_getBufferAddress(&gc->image), rect->x1, rect->y1, rect->x2, rect->y2,
	                                  LLUI_DISPLAY_getStrideInPixels(&gc->image), &memcpy_data);
	g_callback_notification = &_drawing_dma2d_restore_callback;
	UI_DRAWING_DMA2D_start_memcpy(&memcpy_data);
	return DRAWING_RUNNING;
}

// --------------------------------------------------------------------------------
// ui_drawing.h / ui_drawing_dma2d.h functions
// (the function names differ according to the available number of destination formats)
// --------------------------------------------------------------------------------

// See the header file for the function documentation
DRAWING_Status UI_DRAWING_DMA2D_fillRectangle(MICROUI_GraphicsContext *gc, jint x1, jint y1, jint x2, jint y2) {
	UI_DRAWING_DMA2D_wait();

	uint32_t rectangle_width = x2 - x1 + 1;
	uint32_t rectangle_height = y2 - y1 + 1;
	uint32_t stride = LLUI_DISPLAY_getStrideInPixels(&gc->image);

	// configure DMA2D
	g_hdma2d.Init.Mode = DMA2D_R2M;
	g_hdma2d.Init.OutputOffset = stride - rectangle_width;
	_drawing_dma2d_assert_success(HAL_DMA2D_Init(&g_hdma2d));

	// configure environment
	g_callback_notification = &LLUI_DISPLAY_notifyAsynchronousDrawingEnd;
	g_dma2d_running = true;

	// start DMA2D
	uint8_t *destination_address = _drawing_dma2d_adjust_address(LLUI_DISPLAY_getBufferAddress(&gc->image), x1, y1,
	                                                             stride, DRAWING_DMA2D_BPP);
	_drawing_dma2d_prepare_cache(NULL, 0U, 0U, destination_address, stride, rectangle_width, rectangle_height);
	// cppcheck-suppress [misra-c2012-11.4] the DMA2D HAL takes addresses as integers
	_drawing_dma2d_assert_success(HAL_DMA2D_Start_IT(&g_hdma2d, gc->foreground_color, (uint32_t)destination_address,
	                                                 rectangle_width, rectangle_height));

	return DRAWING_RUNNING;
}

// See the header file for the function documentation
DRAWING_Status UI_DRAWING_DMA2D_drawImage(MICROUI_GraphicsContext *gc, MICROUI_Image *image, jint x_src, jint y_src,
                                          jint width, jint height, jint x_dest, jint y_dest, jint alpha) {
	DRAWING_Status ret;
	DRAWING_DMA2D_blending_t dma2d_blending_data;

	if (_drawing_dma2d_is_image_compatible_with_dma2d(gc, image, x_src, y_src, width, height, x_dest, y_dest, alpha,
	                                                  &dma2d_blending_data)) {
		UI_DRAWING_DMA2D_configure_blending(&dma2d_blending_data, true);
		UI_DRAWING_DMA2D_start_blending(&dma2d_blending_data);
		ret = DRAWING_RUNNING;
	} else {
#if defined UI_FEATURE_IMAGE_CUSTOM_FORMATS && (UI_FEATURE_IMAGE_CUSTOM_FORMATS == 1)
		ret = UI_IMAGE_DRAWING_draw(gc, image, x_src, y_src, width, height, x_dest, y_dest, alpha);
#else
		ret = UI_DRAWING_SOFT_drawImage(gc, image, x_src, y_src, width, height, x_dest, y_dest, alpha);
#endif
	}

	return ret;
}

// See the header file for the function documentation
DRAWING_Status UI_DRAWING_DMA2D_copyImage(MICROUI_GraphicsContext *gc, MICROUI_Image *img, jint regionX, jint regionY,
                                          jint width, jint height, jint x, jint y) {
	DRAWING_Status status = DRAWING_DONE;

	status = _draw_region_overlap(gc, img, regionX, regionY, width, height, x, y, 0xff);

	if (DRAWING_RUNNING != status) {
		// the GPU is not running -> use the soft algo
		status = UI_DRAWING_SOFT_copyImage(gc, img, regionX, regionY, width, height, x, y);
	}

	return status;
}

// See the header file for the function documentation
DRAWING_Status UI_DRAWING_DMA2D_drawRegion(MICROUI_GraphicsContext *gc, jint x_src, jint y_src, jint width, jint height,
                                           jint x_dest, jint y_dest, jint alpha) {
	DRAWING_Status ret = _draw_region_overlap(gc, &gc->image, x_src, y_src, width, height, x_dest, y_dest, alpha);

	if (DRAWING_RUNNING != ret) {
		// the GPU is not running -> use the soft algo
#if defined UI_FEATURE_IMAGE_CUSTOM_FORMATS && (UI_FEATURE_IMAGE_CUSTOM_FORMATS == 1)
		// image not compatible with the DMA2D: let the Graphics Engine do the drawing
		ret = UI_IMAGE_DRAWING_draw(gc, &gc->image, x_src, y_src, width, height, x_dest, y_dest, alpha);
#else
		ret = UI_DRAWING_SOFT_drawRegion(gc, x_src, y_src, width, height, x_dest, y_dest, alpha);
#endif
	}
	return ret;
}

// --------------------------------------------------------------------------------
// EOF
// --------------------------------------------------------------------------------
