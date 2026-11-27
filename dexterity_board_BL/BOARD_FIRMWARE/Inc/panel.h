/*
 * panel.h - Control panel logic (Simon Says, LED toggles, slider dimmer)
 * Target: NUCLEO-G474RE, STM32CubeIDE / HAL
 */
#ifndef PANEL_H
#define PANEL_H

#include "main.h"

/* Call once after all MX_..._Init() calls in main.c (USER CODE BEGIN 2). */
void Panel_Init(void);

/* Call every pass of the main while(1) loop (USER CODE BEGIN 3). Non-blocking. */
void Panel_Loop(void);

#endif /* PANEL_H */
