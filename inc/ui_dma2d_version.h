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
 * @brief Minimum version of the MicroUI Abstraction Layer this Abstraction Layer requires.
 * @author MicroEJ Developer Team
 * @version 8.1.1
 */

#ifndef UI_DMA2D_VERSION_H
#define UI_DMA2D_VERSION_H

#ifdef __cplusplus
extern "C" {
#endif

// -----------------------------------------------------------------------------
// Constants
// -----------------------------------------------------------------------------

/**
 * @brief Version of this MicroUI over DMA2D Abstraction Layer, as MAJOR * 10000 + MINOR * 100 + PATCH.
 */
#define UI_DMA2D_ABSTRACTION_LAYER_VERSION 80101

/**
 * @brief Minimum version of the MicroUI Abstraction Layer this Abstraction Layer requires, as
 * MAJOR * 10000 + MINOR * 100 + PATCH.
 *
 * This Abstraction Layer accepts a MicroUI Abstraction Layer from this version up to the next major
 * version, excluded.
 */
#define MINIMUM_MICROUI_ABSTRACTION_LAYER_VERSION 140600

// -----------------------------------------------------------------------------
// EOF
// -----------------------------------------------------------------------------

#ifdef __cplusplus
}
#endif

#endif // UI_DMA2D_VERSION_H
