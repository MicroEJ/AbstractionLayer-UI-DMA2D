/*
 * C
 *
 * Copyright 2026 MicroEJ Corp.
 * Use of this source code is governed by a BSD-style license that can be found with this software.
 *
 * Build: 7E4D1F7C
 */

/**
 * @file
 * @brief Log macros of the MicroUI over DMA2D Abstraction Layer.
 * @author MicroEJ Developer Team
 * @version 8.1.1
 */

#ifndef UI_DMA2D_LOG_H
#define UI_DMA2D_LOG_H

#include "ui_dma2d_configuration.h"
#include "ui_log.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Name of the MicroUI over DMA2D log module: a C identifier, not a string.
 */
#ifndef UI_DMA2D_LOG_MODULE_NAME
#define UI_DMA2D_LOG_MODULE_NAME microui_dma2d
#endif

/**
 * @brief Defines the log module, once in the Abstraction Layer, in its main source file.
 */
#define UI_DMA2D_LOG_DEFINE_MODULE() UI_LOG_DEFINE(UI_DMA2D_LOG_MODULE_NAME, UI_DMA2D_LOG_LEVEL)

/**
 * @brief Declares the log module, once at the top of each other source file that logs.
 */
#define UI_DMA2D_LOG_DECLARE_MODULE() UI_LOG_DECLARE(UI_DMA2D_LOG_MODULE_NAME, UI_DMA2D_LOG_LEVEL)

/**
 * @brief Logs an error. The format has no trailing newline.
 */
#if UI_DMA2D_LOG_LEVEL >= 1U
#define UI_DMA2D_LOG_ERROR(...) UI_LOG_ERROR_PRINT(UI_DMA2D_LOG_MODULE_NAME, __VA_ARGS__)
#else
#define UI_DMA2D_LOG_ERROR(...)
#endif

/**
 * @brief Logs a warning. The format has no trailing newline.
 */
#if UI_DMA2D_LOG_LEVEL >= 2U
#define UI_DMA2D_LOG_WARNING(...) UI_LOG_WARNING_PRINT(UI_DMA2D_LOG_MODULE_NAME, __VA_ARGS__)
#else
#define UI_DMA2D_LOG_WARNING(...)
#endif

/**
 * @brief Logs an informative message. The format has no trailing newline.
 */
#if UI_DMA2D_LOG_LEVEL >= 3U
#define UI_DMA2D_LOG_INFO(...) UI_LOG_INFO_PRINT(UI_DMA2D_LOG_MODULE_NAME, __VA_ARGS__)
#else
#define UI_DMA2D_LOG_INFO(...)
#endif

/**
 * @brief Logs a debug message. The format has no trailing newline.
 */
#if UI_DMA2D_LOG_LEVEL >= 4U
#define UI_DMA2D_LOG_DEBUG(...) UI_LOG_DEBUG_PRINT(UI_DMA2D_LOG_MODULE_NAME, __VA_ARGS__)
#else
#define UI_DMA2D_LOG_DEBUG(...)
#endif

#ifdef __cplusplus
}
#endif

#endif // UI_DMA2D_LOG_H
