# Copyright (c) 2022 Linkedsemi Technology Inc.
# SPDX-License-Identifier: MIT
target_sources(app PRIVATE
    Smbus_mailbox.c
    swmbx_soft.c
    pfr_mailbox_soft.c
)
target_sources_ifdef(CONFIG_PROVISION_SHELL app PRIVATE provision_shell.c)
