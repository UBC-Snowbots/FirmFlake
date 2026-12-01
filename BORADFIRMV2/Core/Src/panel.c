/*
 * panel.c - Control panel logic for NUCLEO-G474RE (STM32CubeIDE / HAL)  v2
 *
 *   Green start button  -> starts Simon Says on the cyan + white lit buttons
 *   Left black button   -> toggles yellow LED
 *   Right black button  -> toggles green LED
 *   Toggle switch       -> red LED on/off
 *   Slider              -> blue LED brightness (TIM3 CH2 PWM on PA7)
 *   LD2 (on the Nucleo) -> heartbeat, blinks while the code is running
 *
 * Scores print over the ST-Link virtual COM port (LPUART1, 115200).
 *
 * v2: all panel pins are defined and configured here (no CubeMX GPIO setup or
 * User Labels needed). Panel_Init also sets the PWM timing and UART baud itself,
 * so it doesn't depend on the clock or CubeMX defaults.
 *
 * CubeMX only needs: TIM3 CH2 PWM (PA7), ADC1 IN1 (PA0), LPUART1 async (PA2/PA3).
 */
#include "panel.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>

extern ADC_HandleTypeDef  hadc1;
extern TIM_HandleTypeDef  htim3;
extern UART_HandleTypeDef hlpuart1;

/* ---------------- Pin map (Nucleo Arduino header label in comments) ---------------- */

/* Inputs: pin -> part -> other side of the part goes to GND */
#define P_START_BTN_PORT   GPIOA
#define P_START_BTN_PIN    GPIO_PIN_10   /* D2  green 22mm button (NC block) */
#define P_CYAN_BTN_PORT    GPIOB
#define P_CYAN_BTN_PIN     GPIO_PIN_5    /* D4  cyan lit button switch */
#define P_WHITE_BTN_PORT   GPIOB
#define P_WHITE_BTN_PIN    GPIO_PIN_4    /* D5  white lit button switch */
#define P_LEFT_BTN_PORT    GPIOB
#define P_LEFT_BTN_PIN     GPIO_PIN_10   /* D6  small black button under yellow LED */
#define P_TOGGLE_SW_PORT   GPIOA
#define P_TOGGLE_SW_PIN    GPIO_PIN_8    /* D7  toggle switch */
#define P_RIGHT_BTN_PORT   GPIOA
#define P_RIGHT_BTN_PIN    GPIO_PIN_9    /* D8  small black button under green LED */

/* Outputs: pin -> resistor -> LED + ; LED - to GND */
#define P_CYAN_LED_PORT    GPIOC
#define P_CYAN_LED_PIN     GPIO_PIN_7    /* D9  cyan lit button LED */
#define P_WHITE_LED_PORT   GPIOB
#define P_WHITE_LED_PIN    GPIO_PIN_6    /* D10 white lit button LED */
#define P_YELLOW_LED_PORT  GPIOA
#define P_YELLOW_LED_PIN   GPIO_PIN_6    /* D12 yellow LED */
#define P_RED_LED_PORT     GPIOB
#define P_RED_LED_PIN      GPIO_PIN_9    /* D14 red LED */
#define P_GREEN_LED_PORT   GPIOB
#define P_GREEN_LED_PIN    GPIO_PIN_8    /* D15 green LED */
#define P_HEARTBEAT_PORT   GPIOA
#define P_HEARTBEAT_PIN    GPIO_PIN_5    /* D13 / on-board LD2 - leave D13 unwired */

/* Blue LED = D11 / PA7 (TIM3 CH2, set in CubeMX). Slider wiper = A0 / PA0 (ADC1 IN1). */

/* ---------------- Settings ---------------- */

/* Green button uses a Normally Closed contact block: with the pull-up it reads
 * HIGH when pressed. If you swap to an NO block, change to GPIO_PIN_RESET. */
#define START_PRESSED_LEVEL   GPIO_PIN_SET

/* Set to 1 if the blue LED gets brighter at the wrong end of the slider. */
#define SLIDER_REVERSED       0

#define UART_BAUD             115200u
#define PWM_TICK_HZ           1000000u   /* timer counts at 1 MHz */
#define PWM_TOP               255u       /* 1 MHz / 256 = ~3.9 kHz, no flicker */

#define DEBOUNCE_MS           25u
#define SLIDER_PERIOD_MS      20u
#define HEARTBEAT_MS          250u

#define PAUSE_BEFORE_SHOW_MS  600u
#define GAP_MS                250u
#define INPUT_TIMEOUT_MS      5000u
#define ROUND_WON_PAUSE_MS    700u
#define MAX_STEPS             50u

/* ---------------- GPIO setup ---------------- */

static void InitInput(GPIO_TypeDef *port, uint16_t pin)
{
  GPIO_InitTypeDef g = {0};
  g.Pin  = pin;
  g.Mode = GPIO_MODE_INPUT;
  g.Pull = GPIO_PULLUP;
  HAL_GPIO_Init(port, &g);
}

static void InitOutput(GPIO_TypeDef *port, uint16_t pin)
{
  GPIO_InitTypeDef g = {0};
  HAL_GPIO_WritePin(port, pin, GPIO_PIN_RESET);
  g.Pin   = pin;
  g.Mode  = GPIO_MODE_OUTPUT_PP;
  g.Pull  = GPIO_NOPULL;
  g.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(port, &g);
}

static void ConfigurePins(void)
{
  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_GPIOB_CLK_ENABLE();
  __HAL_RCC_GPIOC_CLK_ENABLE();

  InitInput(P_START_BTN_PORT, P_START_BTN_PIN);
  InitInput(P_CYAN_BTN_PORT,  P_CYAN_BTN_PIN);
  InitInput(P_WHITE_BTN_PORT, P_WHITE_BTN_PIN);
  InitInput(P_LEFT_BTN_PORT,  P_LEFT_BTN_PIN);
  InitInput(P_RIGHT_BTN_PORT, P_RIGHT_BTN_PIN);
  InitInput(P_TOGGLE_SW_PORT, P_TOGGLE_SW_PIN);

  InitOutput(P_CYAN_LED_PORT,   P_CYAN_LED_PIN);
  InitOutput(P_WHITE_LED_PORT,  P_WHITE_LED_PIN);
  InitOutput(P_YELLOW_LED_PORT, P_YELLOW_LED_PIN);
  InitOutput(P_RED_LED_PORT,    P_RED_LED_PIN);
  InitOutput(P_GREEN_LED_PORT,  P_GREEN_LED_PIN);
  InitOutput(P_HEARTBEAT_PORT,  P_HEARTBEAT_PIN);
}

/* ---------------- Debounced buttons ---------------- */

typedef struct {
  GPIO_TypeDef *port;
  uint16_t      pin;
  GPIO_PinState pressedLevel;
  GPIO_PinState raw;
  GPIO_PinState stable;
  uint32_t      changedAt;
  uint8_t       pressed;      /* 1 for exactly one loop per press */
} Button;

#define BUTTON(port_, pin_, level_) { .port = (port_), .pin = (pin_), .pressedLevel = (level_) }

static Button startBtn = BUTTON(P_START_BTN_PORT, P_START_BTN_PIN, START_PRESSED_LEVEL);
static Button cyanBtn  = BUTTON(P_CYAN_BTN_PORT,  P_CYAN_BTN_PIN,  GPIO_PIN_RESET);
static Button whiteBtn = BUTTON(P_WHITE_BTN_PORT, P_WHITE_BTN_PIN, GPIO_PIN_RESET);
static Button leftBtn  = BUTTON(P_LEFT_BTN_PORT,  P_LEFT_BTN_PIN,  GPIO_PIN_RESET);
static Button rightBtn = BUTTON(P_RIGHT_BTN_PORT, P_RIGHT_BTN_PIN, GPIO_PIN_RESET);
static Button toggleSw = BUTTON(P_TOGGLE_SW_PORT, P_TOGGLE_SW_PIN, GPIO_PIN_RESET); /* ON = closed = LOW */

static void Button_Begin(Button *b)
{
  b->raw = b->stable = HAL_GPIO_ReadPin(b->port, b->pin);
  b->changedAt = HAL_GetTick();
  b->pressed = 0;
}

static void Button_Update(Button *b)
{
  uint32_t now = HAL_GetTick();
  GPIO_PinState r = HAL_GPIO_ReadPin(b->port, b->pin);

  b->pressed = 0;
  if (r != b->raw) {
    b->raw = r;
    b->changedAt = now;
  }
  if (b->stable != b->raw && (now - b->changedAt) >= DEBOUNCE_MS) {
    b->stable = b->raw;
    if (b->stable == b->pressedLevel) b->pressed = 1;
  }
}

static int Button_JustPressed(const Button *b) { return b->pressed; }
static int Button_IsDown(const Button *b)      { return b->stable == b->pressedLevel; }

/* ---------------- Helpers ---------------- */

static void Led(GPIO_TypeDef *port, uint16_t pin, int on)
{
  HAL_GPIO_WritePin(port, pin, on ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

static void Log(const char *fmt, ...)
{
  char buf[80];
  va_list ap;
  va_start(ap, fmt);
  int n = vsnprintf(buf, sizeof buf, fmt, ap);
  va_end(ap);
  if (n <= 0) return;
  if (n >= (int)sizeof buf) n = sizeof buf - 1;
  HAL_UART_Transmit(&hlpuart1, (uint8_t *)buf, (uint16_t)n, 50);
}

/* ---------------- Simon Says ---------------- */

typedef enum {
  SIMON_IDLE,
  SIMON_PAUSE_BEFORE_SHOW,
  SIMON_SHOW_ON,
  SIMON_SHOW_OFF,
  SIMON_WAIT_INPUT,
  SIMON_ROUND_WON,
  SIMON_GAME_OVER
} SimonState;

static uint8_t    seq[MAX_STEPS];   /* 0 = cyan, 1 = white */
static uint8_t    seqLen;
static uint8_t    stepIdx;
static SimonState state = SIMON_IDLE;
static uint32_t   stateAt;

static void Enter(SimonState s) { state = s; stateAt = HAL_GetTick(); }
static uint32_t Elapsed(void)   { return HAL_GetTick() - stateAt; }

/* Flashes speed up as the sequence grows. */
static uint32_t OnTime(void)
{
  int32_t t = 550 - 25 * (int32_t)seqLen;
  return (t < 180) ? 180u : (uint32_t)t;
}

static void SetSimonLeds(int cyan, int white)
{
  Led(P_CYAN_LED_PORT,  P_CYAN_LED_PIN,  cyan);
  Led(P_WHITE_LED_PORT, P_WHITE_LED_PIN, white);
}

static void ShowStep(uint8_t colour)
{
  SetSimonLeds(colour == 0, colour == 1);
}

static void AddStep(void)
{
  if (seqLen < MAX_STEPS) seq[seqLen++] = (uint8_t)(rand() & 1);
  stepIdx = 0;
}

static void StartGame(void)
{
  srand(HAL_GetTick() ^ SysTick->VAL);  /* press timing = good random seed */
  seqLen = 0;
  AddStep();
  SetSimonLeds(0, 0);
  Log("Simon: watch the lights!\r\n");
  Enter(SIMON_PAUSE_BEFORE_SHOW);
}

static void GameOver(void)
{
  Log("Game over! Score: %u\r\n", (unsigned)(seqLen - 1));
  Enter(SIMON_GAME_OVER);
}

static void Simon_Update(void)
{
  switch (state) {
    case SIMON_IDLE:
      /* Not playing: lit buttons just light while held. */
      SetSimonLeds(Button_IsDown(&cyanBtn), Button_IsDown(&whiteBtn));
      break;

    case SIMON_PAUSE_BEFORE_SHOW:
      SetSimonLeds(0, 0);
      if (Elapsed() >= PAUSE_BEFORE_SHOW_MS) {
        stepIdx = 0;
        ShowStep(seq[0]);
        Enter(SIMON_SHOW_ON);
      }
      break;

    case SIMON_SHOW_ON:
      if (Elapsed() >= OnTime()) {
        SetSimonLeds(0, 0);
        Enter(SIMON_SHOW_OFF);
      }
      break;

    case SIMON_SHOW_OFF:
      if (Elapsed() >= GAP_MS) {
        stepIdx++;
        if (stepIdx < seqLen) {
          ShowStep(seq[stepIdx]);
          Enter(SIMON_SHOW_ON);
        } else {
          stepIdx = 0;
          Enter(SIMON_WAIT_INPUT);
        }
      }
      break;

    case SIMON_WAIT_INPUT: {
      int guess = -1;

      SetSimonLeds(Button_IsDown(&cyanBtn), Button_IsDown(&whiteBtn)); /* press feedback */

      if (Button_JustPressed(&cyanBtn))       guess = 0;
      else if (Button_JustPressed(&whiteBtn)) guess = 1;

      if (guess < 0) {
        if (Elapsed() > INPUT_TIMEOUT_MS) GameOver();
        break;
      }
      if (guess != seq[stepIdx]) {
        GameOver();
        break;
      }
      stepIdx++;
      stateAt = HAL_GetTick();   /* reset timeout after each correct press */
      if (stepIdx == seqLen) {
        Log("Round %u cleared\r\n", (unsigned)seqLen);
        Enter(SIMON_ROUND_WON);
      }
      break;
    }

    case SIMON_ROUND_WON:
      if (Elapsed() < 300) SetSimonLeds(Button_IsDown(&cyanBtn), Button_IsDown(&whiteBtn));
      else                 SetSimonLeds(0, 0);

      if (Elapsed() >= ROUND_WON_PAUSE_MS) {
        if (seqLen >= MAX_STEPS) {
          Log("You beat Simon!\r\n");
          Enter(SIMON_GAME_OVER);
        } else {
          AddStep();
          Enter(SIMON_PAUSE_BEFORE_SHOW);
        }
      }
      break;

    case SIMON_GAME_OVER: {
      /* Both lit buttons blink 4 times, then back to idle. */
      uint32_t phase = Elapsed() / 200u;
      if (phase >= 8u) {
        SetSimonLeds(0, 0);
        Enter(SIMON_IDLE);
      } else {
        int on = (phase % 2u) == 0u;
        SetSimonLeds(on, on);
      }
      break;
    }
  }
}

/* ---------------- Slider -> blue LED ---------------- */

/* Make TIM3 count at 1 MHz with a 0..255 range, whatever the system clock is. */
static void ConfigurePwmTiming(void)
{
  uint32_t timClk = HAL_RCC_GetPCLK1Freq();
  if ((RCC->CFGR & RCC_CFGR_PPRE1_2) != 0U) timClk *= 2U;   /* APB1 divided -> timer clock x2 */

  uint32_t psc = (timClk / PWM_TICK_HZ);
  if (psc > 0U) psc -= 1U;

  __HAL_TIM_SET_PRESCALER(&htim3, psc);
  __HAL_TIM_SET_AUTORELOAD(&htim3, PWM_TOP);
  __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_2, 0);
  htim3.Instance->EGR = TIM_EGR_UG;   /* load the new values now */
}

static uint32_t ReadSlider(void)   /* 0..4095 */
{
  uint32_t v = 0;
  HAL_ADC_Start(&hadc1);
  if (HAL_ADC_PollForConversion(&hadc1, 2) == HAL_OK) v = HAL_ADC_GetValue(&hadc1);
  HAL_ADC_Stop(&hadc1);
  return v;
}

static void Slider_Update(void)
{
  static uint32_t lastRead;
  uint32_t now = HAL_GetTick();
  if (now - lastRead < SLIDER_PERIOD_MS) return;
  lastRead = now;

  uint32_t raw = ReadSlider() & 0x0FFFu;
#if SLIDER_REVERSED
  raw = 4095u - raw;
#endif
  uint32_t brightness = raw >> 4;      /* 0..255 */
  if (brightness < 8u) brightness = 0; /* fully off at the bottom */
  __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_2, brightness);
}

/* ---------------- Top-right LEDs ---------------- */

static uint8_t yellowOn;
static uint8_t greenOn;

static void TopRight_Update(void)
{
  if (Button_JustPressed(&leftBtn))  yellowOn = !yellowOn;
  if (Button_JustPressed(&rightBtn)) greenOn  = !greenOn;

  Led(P_YELLOW_LED_PORT, P_YELLOW_LED_PIN, yellowOn);
  Led(P_GREEN_LED_PORT,  P_GREEN_LED_PIN,  greenOn);
  Led(P_RED_LED_PORT,    P_RED_LED_PIN,    Button_IsDown(&toggleSw));
}

/* ---------------- Heartbeat ---------------- */

static void Heartbeat_Update(void)
{
  static uint32_t last;
  uint32_t now = HAL_GetTick();
  if (now - last >= HEARTBEAT_MS) {
    last = now;
    HAL_GPIO_TogglePin(P_HEARTBEAT_PORT, P_HEARTBEAT_PIN);
  }
}

/* ---------------- Public API ---------------- */

void Panel_Init(void)
{
  /* On the G4, PB4/PB6/PA9/PA10 have USB-C "dead battery" pull-downs enabled at
   * reset. They would make buttons read as pressed. Turn them off. */
  HAL_PWREx_DisableUCPDDeadBattery();

  ConfigurePins();
  HAL_Delay(5);   /* let the pull-ups settle before reading the buttons */

  Button_Begin(&startBtn);
  Button_Begin(&cyanBtn);
  Button_Begin(&whiteBtn);
  Button_Begin(&leftBtn);
  Button_Begin(&rightBtn);
  Button_Begin(&toggleSw);

  /* Serial: force 115200 in case CubeMX left a different default. */
  if (hlpuart1.Init.BaudRate != UART_BAUD) {
    hlpuart1.Init.BaudRate = UART_BAUD;
    HAL_UART_Init(&hlpuart1);
  }

  /* Slider ADC + blue LED PWM */
  HAL_ADCEx_Calibration_Start(&hadc1, ADC_SINGLE_ENDED);
  ConfigurePwmTiming();
  HAL_TIM_PWM_Start(&htim3, TIM_CHANNEL_2);

  Log("\r\nControl panel ready. Press the green button to play Simon.\r\n");
}

void Panel_Loop(void)
{
  Button_Update(&startBtn);
  Button_Update(&cyanBtn);
  Button_Update(&whiteBtn);
  Button_Update(&leftBtn);
  Button_Update(&rightBtn);
  Button_Update(&toggleSw);

  if (Button_JustPressed(&startBtn)) StartGame();

  Simon_Update();
  TopRight_Update();
  Slider_Update();
  Heartbeat_Update();
}
