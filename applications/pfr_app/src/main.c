/*
 * Hello PFR sample for Linkedsemi QSH
 * SPDX-License-Identifier: Apache-2.0
 */

#include <stdio.h>
#include <zephyr/kernel.h>

int main(void)
{
	printf("Hello PFR! Board: %s\n", CONFIG_BOARD_TARGET);
	printk("Hello PFR from printk.\n");

	return 0;
}
