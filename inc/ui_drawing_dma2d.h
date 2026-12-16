/*
 * C
 *
 * Copyright 2019-2026 MicroEJ Corp.
 * Use of this source code is governed by a BSD-style license that can be found with this software.
 * Build: 7E4D1F7C
 */

#ifndef UI_DRAWING_DMA2D_H
#define UI_DRAWING_DMA2D_H
#ifdef __cplusplus
extern "C" {
#endif

/**
 * @file
 * @brief Implementation of a set of ui_drawing.h drawing functions (MicroUI library). These are
 * implementations over the STM32 DMA2D (ChromART) and the destination buffer format is the format
 * specified in the VEE port. When the drawing cannot be performed by the GPU, the software
 * implementation is used insted.
 *
 * @author MicroEJ Developer Team
 * @version 8.1.1
 */

// --------------------------------------------------------------------------------
// Includes
// --------------------------------------------------------------------------------

#include <LLUI_DISPLAY_impl.h>

#include "ui_drawing.h"

#ifdef STM32F4XX
#include "stm32f4xx_hal.h"
#endif

#ifdef STM32F7XX
#include "stm32f7xx_hal.h"
#endif

#ifdef STM32H7XX
#include "stm32h7xx_hal.h"
#endif

#ifdef STM32H7RSXX
#include "stm32h7rsxx_hal.h"
#endif

#ifdef STM32H5XX
#include "stm32h5xx_hal.h"
#endif

#ifdef STM32U5XX
#include "stm32u5xx_hal.h"
#endif

#ifdef STM32L4XX
#include "stm32l4xx_hal.h"
#endif

// after the HAL, so that the configuration reads __DCACHE_PRESENT
#include "ui_dma2d_configuration.h"

#ifndef HAL_DMA2D_MODULE_ENABLED
#error \
	"Define STM32F4XX, STM32F7XX, STM32H7XX, STM32H7RSXX, STM32H5XX, STM32U5XX or STM32L4XX, or include the STM32 HAL in ui_dma2d_configuration.h"
#endif

// --------------------------------------------------------------------------------
// Defines
// --------------------------------------------------------------------------------

#if !defined(UI_GC_SUPPORTED_FORMATS) || (UI_GC_SUPPORTED_FORMATS <= 1)

/*
 * The functions UI_DRAWING_DMA2D_xxx() are directly called by LLUI_PAINTER_impl.c
 * and LLDW_PAINTER_impl.c. This file overrides each function independently to use the
 * DMA2D.
 */

/** @cond */
#define UI_DRAWING_DMA2D_fillRectangle UI_DRAWING_fillRectangle
#define UI_DRAWING_DMA2D_drawImage UI_DRAWING_drawImage
#define UI_DRAWING_DMA2D_copyImage UI_DRAWING_copyImage
#define UI_DRAWING_DMA2D_drawRegion UI_DRAWING_drawRegion
/** @endcond */

#else // !defined(UI_GC_SUPPORTED_FORMATS) || (UI_GC_SUPPORTED_FORMATS <= 1)

/*
 * The functions UI_DRAWING_DMA2D_xxx() are indirectly called through some tables.
 * The functions have got the identifier "0" as suffix. This file overrides each function
 * independently to use the DMA2D.
 */

/** @cond */
#define UI_DRAWING_DMA2D_fillRectangle UI_DRAWING_fillRectangle_0
#define UI_DRAWING_DMA2D_drawImage UI_DRAWING_drawImage_0
#define UI_DRAWING_DMA2D_copyImage UI_DRAWING_copyImage_0
#define UI_DRAWING_DMA2D_drawRegion UI_DRAWING_drawRegion_0
/** @endcond */

#endif // !defined(UI_GC_SUPPORTED_FORMATS) || (UI_GC_SUPPORTED_FORMATS <= 1)

// -----------------------------------------------------------------------------
// Types
// -----------------------------------------------------------------------------

/**
 * @brief Feature "memcpy" data. The function "UI_DRAWING_DMA2D_configure_memcpy()" fills
 * it with the given arguments. In a second time, this structure must be given to
 * "UI_DRAWING_DMA2D_start_memcpy()".
 */
typedef struct {
	uint8_t *src_address;
	uint8_t *dest_address;
	uint16_t width;
	uint16_t height;
	uint32_t stride;
} DRAWING_DMA2D_memcpy;

/**
 * @brief The blending of a region of an image over a region of the destination by the DMA2D.
 *
 * The caller fills it, then gives it to UI_DRAWING_DMA2D_configure_blending() and to
 * UI_DRAWING_DMA2D_start_blending().
 */
typedef struct {
	/** @brief The address of the source image. */
	uint8_t *src_address;
	/** @brief The address of the destination. */
	uint8_t *dest_address;
	/** @brief The stride of the source image, in pixels. */
	uint32_t src_stride;
	/** @brief The stride of the destination, in pixels. */
	uint32_t dest_stride;
	/** @brief The width of the destination, in pixels. */
	jchar dest_width;
	/** @brief The height of the destination, in pixels. */
	jchar dest_height;
	/** @brief The X coordinate of the region in the source image. */
	jint x_src;
	/** @brief The Y coordinate of the region in the source image. */
	jint y_src;
	/** @brief The width of the region, in pixels. */
	jint width;
	/** @brief The height of the region, in pixels. */
	jint height;
	/** @brief The X coordinate of the region in the destination. */
	jint x_dest;
	/** @brief The Y coordinate of the region in the destination. */
	jint y_dest;
	/**
	 * @brief The opacity to apply, from 0 to 255; for an A4 or an A8 image, the opacity in the bits 24 to 31 and the
	 * color in the bits 0 to 23.
	 */
	jint alpha;
	/** @brief The format of the source image, as a DMA2D input color mode (DMA2D_INPUT_xxx). */
	uint32_t src_dma2d_format;
	/** @brief The number of bits per pixel of the source image. */
	uint32_t src_bpp;
	/** @brief True when the source replaces the destination, which the DMA2D then copies instead of blending. */
	bool copy;
} DRAWING_DMA2D_blending_t;

// --------------------------------------------------------------------------------
// Public API
// --------------------------------------------------------------------------------

/**
 * @brief Initializes this library.
 *
 * @param[in] binary_semaphore_handle a binary semaphore. It must initialized in such
 * a way that the semaphore must first be 'given' before it can be 'taken'.
 */
void UI_DRAWING_DMA2D_initialize(void *binary_semaphore_handle);

/**
 * @brief STM32 HAL DMA2D implementation. DMA2D IRQ handler must call this function.
 * This function calls the STM32 HAL DMA2D "HAL_DMA2D_IRQHandler()" function. Then it
 * marks the DMA2D free, and calls the notification chosen by the last configuration:
 * "LLUI_DISPLAY_notifyAsynchronousDrawingEnd" for a drawing that ends here, or the callback
 * of a memcpy or of a restore. A blending configured with "notify_drawing_end" false
 * notifies nothing.
 */
void UI_DRAWING_DMA2D_IRQHandler(void);

/**
 * @brief Configures the copy from a buffer to another buffer.
 *
 * @param[in] srcAddr the address of the buffer to copy.
 * @param[in] destAddr the address of the destination buffer.
 * @param[in] xmin the top-left X coordinate of the rectangle to copy.
 * @param[in] ymin the top-left Y coordinate of the rectangle to copy.
 * @param[in] xmax the bottom-right X coordinate of the rectangle to copy.
 * @param[in] ymax the bottom-right Y coordinate of the rectangle to copy.
 * @param[in] stride the buffer row stride in pixels (usually equal to the buffer width)
 * @param[out] memcpy_data the internal representation of the memcpy to perform.
 */
void UI_DRAWING_DMA2D_configure_memcpy(uint8_t *srcAddr, uint8_t *destAddr, uint32_t xmin, uint32_t ymin, uint32_t xmax,
                                       uint32_t ymax, uint32_t stride, DRAWING_DMA2D_memcpy *memcpy_data);

/**
 * @brief Starts the copy previously configured by a call to "UI_DRAWING_DMA2D_configure_memcpy()".
 *
 * @param[in] memcpy_data the internal representation of the memcpy to perform.
 */
void UI_DRAWING_DMA2D_start_memcpy(DRAWING_DMA2D_memcpy *memcpy_data);

/**
 * @brief Notifies the end of the copy (callback called by the the framework).
 *
 * The caller of memcpy should implement this function to be notified about the end of
 * the copy. A default implementation is available which does noting.
 *
 * @param[in] from_isr true when this function is called under an interrupt context.
 */
void UI_DRAWING_DMA2D_memcpy_callback(bool from_isr);

/**
 * @brief Waits until the DMA2D is free, then configures its layers and its mode for the given blending.
 *
 * The transfer starts with UI_DRAWING_DMA2D_start_blending().
 *
 * @param[in] blending the blending to perform.
 * @param[in] notify_drawing_end true when the end of the transfer calls LLUI_DISPLAY_notifyAsynchronousDrawingEnd(),
 * false when the end of the transfer only marks the DMA2D free.
 */
void UI_DRAWING_DMA2D_configure_blending(const DRAWING_DMA2D_blending_t *blending, bool notify_drawing_end);

/**
 * @brief Starts the transfer configured by UI_DRAWING_DMA2D_configure_blending(), after the data cache maintenance
 * of its source and its destination.
 *
 * This function never waits: it returns as soon as the transfer is started.
 *
 * @param[in] blending the blending given to UI_DRAWING_DMA2D_configure_blending().
 */
void UI_DRAWING_DMA2D_start_blending(const DRAWING_DMA2D_blending_t *blending);

/**
 * @brief Returns once the DMA2D has ended its current transfer, or at once when the DMA2D is free.
 */
void UI_DRAWING_DMA2D_wait(void);

// --------------------------------------------------------------------------------
// ui_drawing.h API
// (the function names differ according to the available number of destination formats)
// --------------------------------------------------------------------------------

// cppcheck-suppress-begin [misra-c2012-17.3] one destination format: redeclares the function of ui_drawing.h

/**
 * @brief Implementation of fillRectangle over the DMA2D. See ui_drawing.h
 *
 * @param[in] gc the MicroUI GraphicsContext target.
 * @param[in] x1 the top-left pixel X coordinate.
 * @param[in] y1 the top-left pixel Y coordinate.
 * @param[in] x2 the bottom-right pixel X coordinate.
 * @param[in] y2 the bottom-right pixel Y coordinate.
 *
 * @return the drawing status.
 */
DRAWING_Status UI_DRAWING_DMA2D_fillRectangle(MICROUI_GraphicsContext *gc, jint x1, jint y1, jint x2, jint y2);

/**
 * @brief Implementation of drawImage over the DMA2D. See ui_drawing.h
 *
 * @param[in] gc the MicroUI GraphicsContext target.
 * @param[in] img the MicroUI Image to draw.
 * @param[in] regionX the x coordinate of the upper-left corner of the region to copy.
 * @param[in] regionY the y coordinate of the upper-left corner of the region to copy.
 * @param[in] width the width of the region to copy.
 * @param[in] height the height of the region to copy.
 * @param[in] x the x coordinate of the top-left point in the destination.
 * @param[in] y the y coordinate of the top-left point in the destination.
 * @param[in] alpha the opacity level to apply to the region.
 *
 * @return the drawing status.
 */
DRAWING_Status UI_DRAWING_DMA2D_drawImage(MICROUI_GraphicsContext *gc, MICROUI_Image *img, jint regionX, jint regionY,
                                          jint width, jint height, jint x, jint y, jint alpha);

/**
 * @brief Implementation of copyImage over the DMA2D. See ui_drawing.h
 *
 * @param[in] gc the MicroUI GraphicsContext target.
 * @param[in] img the MicroUI Image to copy.
 * @param[in] regionX the x coordinate of the upper-left corner of the region to copy.
 * @param[in] regionY the y coordinate of the upper-left corner of the region to copy.
 * @param[in] width the width of the region to copy.
 * @param[in] height the height of the region to copy.
 * @param[in] x the x coordinate of the top-left point in the destination.
 * @param[in] y the y coordinate of the top-left point in the destination.
 *
 * @return the drawing status.
 */
DRAWING_Status UI_DRAWING_DMA2D_copyImage(MICROUI_GraphicsContext *gc, MICROUI_Image *img, jint regionX, jint regionY,
                                          jint width, jint height, jint x, jint y);

/**
 * @brief Implementation of drawRegion over the DMA2D. See ui_drawing.h
 *
 * @param[in] gc the MicroUI GraphicsContext source and target.
 * @param[in] regionX the x coordinate of the upper-left corner of the region to copy.
 * @param[in] regionY the y coordinate of the upper-left corner of the region to copy.
 * @param[in] width the width of the region to copy.
 * @param[in] height the height of the region to copy.
 * @param[in] x the x coordinate of the top-left point in the destination.
 * @param[in] y the y coordinate of the top-left point in the destination.
 * @param[in] alpha the opacity level to apply to the region.
 *
 * @return the drawing status.
 */
DRAWING_Status UI_DRAWING_DMA2D_drawRegion(MICROUI_GraphicsContext *gc, jint regionX, jint regionY, jint width,
                                           jint height, jint x, jint y, jint alpha);
// cppcheck-suppress-end [misra-c2012-17.3]

// --------------------------------------------------------------------------------
// EOF
// --------------------------------------------------------------------------------

#ifdef __cplusplus
}
#endif
#endif // UI_DRAWING_DMA2D_H
