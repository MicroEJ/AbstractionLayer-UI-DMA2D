/*
 * C
 *
 * Copyright 2023-2026 MicroEJ Corp.
 * Use of this source code is governed by a BSD-style license that can be found with this software.
 *
 * Build: 7E4D1F7C
 */

/**
 * @file
 * @brief This file provides the configuration of ui_drawing_dma2d.c.
 *
 * Refer to the VEE Porting Guide > Graphics User Interface > C Module documentation to have more information about the
 * features of this Abstraction Layer, how to use it and how to configure it.
 *
 * @author MicroEJ Developer Team
 * @version 8.1.1
 */

#ifndef UI_DMA2D_CONFIGURATION_H
#define UI_DMA2D_CONFIGURATION_H

#if defined __cplusplus
extern "C" {
#endif

// -----------------------------------------------------------------------------
// Includes
// -----------------------------------------------------------------------------

#include "ui_configuration.h"

// -----------------------------------------------------------------------------
// Cache Management Options
// -----------------------------------------------------------------------------

/**
 * @brief Value to disable the cache management
 * @see DRAWING_DMA2D_CACHE_MANAGEMENT
 */
#define DRAWING_DMA2D_CACHE_MANAGEMENT_DISABLED (0U)

/**
 * @brief Value to enable the cache management
 * @see DRAWING_DMA2D_CACHE_MANAGEMENT
 */
#define DRAWING_DMA2D_CACHE_MANAGEMENT_ENABLED (1U)

// -----------------------------------------------------------------------------
// Cache Management Configuration
// -----------------------------------------------------------------------------

#if !defined(__DCACHE_PRESENT) || (__DCACHE_PRESENT == 0U)

/**
 * @brief This MCU does not have or does not use a cache. Cache management in ui_drawing_dma2d.c is disabled.
 */
#define DRAWING_DMA2D_CACHE_MANAGEMENT (DRAWING_DMA2D_CACHE_MANAGEMENT_DISABLED)

#else // !defined (__DCACHE_PRESENT) || (__DCACHE_PRESENT == 0U)

/**
 * @brief This MCU has a data cache: the BSP chooses whether this Abstraction Layer maintains it.
 *
 * Only the CPU goes through the data cache: the DMA2D reads and writes the memory behind it. When the maintenance is
 * enabled, this Abstraction Layer cleans the cache lines of the source and of the destination before each transfer,
 * and invalidates the cache lines of the destination after the transfer. Over DRAWING_DMA2D_CACHE_BY_ADDRESS_MAX_SIZE
 * bytes, it cleans the whole data cache before the transfer, and cleans and invalidates it after the transfer. The
 * maintenance never loses a write of the CPU, in any memory region.
 *
 * The attributes that the MPU gives to the memory regions tell whether the maintenance is required. They apply to all
 * the memory that the DMA2D reads or writes: the display buffers, the images heap and the BufferedImage buffers.
 *
 * - A region that is not cacheable needs no maintenance. On a Cortex-M7, a region that the MPU sets shareable is not
 *   cached either, whatever its other attributes.
 * - A cacheable write-through region needs the maintenance: the CPU may read some lines of the destination that it
 *   loaded in the cache before the transfer.
 * - A cacheable write-back region needs the maintenance: the DMA2D does not read the writes of the CPU that are in the
 *   cache only, and the CPU may read some lines of the destination that it loaded in the cache before the transfer.
 *
 * Enable the maintenance as soon as the DMA2D accesses a cacheable region. When the data cache is enabled, the internal
 * RAM is cacheable and write-back by default, even when no MPU region covers it.
 * To enable it, define DRAWING_DMA2D_CACHE_MANAGEMENT to DRAWING_DMA2D_CACHE_MANAGEMENT_ENABLED in the file
 * veeport_configuration.h of the VEE Port.
 *
 * Recommended configuration, tested on the STM32F7508-DK with the SDRAM at 0xC0000000:
 *
 * - The SDRAM is cacheable and write-back, and the maintenance is enabled:
 *      MPU_InitStruct.BaseAddress = 0xC0000000;
 *      MPU_InitStruct.Size = MPU_REGION_SIZE_8MB;
 *      MPU_InitStruct.TypeExtField = MPU_TEX_LEVEL0;
 *      MPU_InitStruct.IsBufferable = MPU_ACCESS_BUFFERABLE;
 *      MPU_InitStruct.IsCacheable = MPU_ACCESS_CACHEABLE;
 *      MPU_InitStruct.IsShareable = MPU_ACCESS_NOT_SHAREABLE;
 *      MPU_InitStruct.Number = <number of the region of the SDRAM>;
 *      HAL_MPU_ConfigRegion(&MPU_InitStruct);
 *   A write-through region (MPU_ACCESS_NOT_BUFFERABLE) also works with the maintenance enabled.
 *
 * - The display buffers are in a region of the SDRAM that is not cacheable. The LCD-TFT display controller also reads
 *   them behind the cache, and this Abstraction Layer does not clean the cache for it. This region overrides the
 *   attributes of the SDRAM region, because its number is higher:
 *      MPU_InitStruct.BaseAddress = <address of the display buffers>;
 *      MPU_InitStruct.Size = <size of the display buffers>;
 *      MPU_InitStruct.TypeExtField = MPU_TEX_LEVEL1;
 *      MPU_InitStruct.IsBufferable = MPU_ACCESS_NOT_BUFFERABLE;
 *      MPU_InitStruct.IsCacheable = MPU_ACCESS_NOT_CACHEABLE;
 *      MPU_InitStruct.IsShareable = MPU_ACCESS_NOT_SHAREABLE;
 *      MPU_InitStruct.Number = <a number higher than the number of the region of the SDRAM>;
 *      HAL_MPU_ConfigRegion(&MPU_InitStruct);
 *
 * - The internal RAM keeps its default configuration.
 *
 * The application notes AN4838 and AN4839 of ST describe the MPU attributes and the data cache:
 * https://www.st.com/resource/en/application_note/an4838-introduction-to-memory-protection-unit-management-on-stm32-mcus-stmicroelectronics.pdf
 * https://www.st.com/resource/en/application_note/an4839-level-1-cache-on-stm32f7-series-and-stm32h7-series-stmicroelectronics.pdf
 */
#ifndef DRAWING_DMA2D_CACHE_MANAGEMENT
#define DRAWING_DMA2D_CACHE_MANAGEMENT (DRAWING_DMA2D_CACHE_MANAGEMENT_DISABLED)
#endif

#endif // !defined (__DCACHE_PRESENT) || (__DCACHE_PRESENT == 0U)

#if DRAWING_DMA2D_CACHE_MANAGEMENT == DRAWING_DMA2D_CACHE_MANAGEMENT_ENABLED

/**
 * @brief The size in bytes of a memory area up to which the cache maintenance works line per line, by address.
 *
 * Over this size, the cache maintenance works on the whole data cache, which costs less than a maintenance line per
 * line of a large area. The area of a drawing covers all the lines of its rows in the destination, stride included.
 *
 * The default value is the size of the data cache of the STM32F76x, STM32F77x, STM32H74x and STM32H75x MCUs: an
 * operation on the whole data cache costs one operation per line of the cache, so the two costs meet near the size of
 * the cache. The VEE Port of an MCU with another data cache size can set this option to that size.
 *
 * To change it, define it in the file veeport_configuration.h of the VEE Port.
 */
#ifndef DRAWING_DMA2D_CACHE_BY_ADDRESS_MAX_SIZE
#define DRAWING_DMA2D_CACHE_BY_ADDRESS_MAX_SIZE (16384U)
#endif

#endif // DRAWING_DMA2D_CACHE_MANAGEMENT == DRAWING_DMA2D_CACHE_MANAGEMENT_ENABLED

// -----------------------------------------------------------------------------
// Log Options
// -----------------------------------------------------------------------------

/**
 * @brief Level of the MicroUI over DMA2D log module: one of the VEEPORT_LOGGER_LEVEL_* values of the VEE Port
 * Essentials logger.
 */
#ifndef UI_DMA2D_LOG_LEVEL
#define UI_DMA2D_LOG_LEVEL 2
#endif

// --------------------------------------------------------------------------------
// EOF
// --------------------------------------------------------------------------------

#ifdef __cplusplus
}
#endif

#endif // UI_DMA2D_CONFIGURATION_H
