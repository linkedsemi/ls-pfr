/*
 * Copyright (c) 2022 Linkedsemi Technology Inc.
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "pfr/pfr_common.h"

int pfr_active_verify(struct pfr_manifest *manifest);
int pfr_recovery_verify(struct pfr_manifest *manifest);

