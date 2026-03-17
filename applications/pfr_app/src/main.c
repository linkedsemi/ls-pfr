/*
 * Hello PFR sample for Linkedsemi QSH
 * SPDX-License-Identifier: Apache-2.0
 */

#include <stdio.h>
#include <zephyr/kernel.h>
// #include "AspeedStateMachine/AspeedStateMachine.h"

int main(void)
{
	printf("Hello PFR! Board: %s\n", CONFIG_BOARD);
	printk("Hello PFR from printk.\n");
	// AspeedStateMachine();
	return 0;
}
