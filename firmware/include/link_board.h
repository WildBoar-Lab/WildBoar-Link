#pragma once

#ifndef LINK_UART_RX
#define LINK_UART_RX 21
#endif
#ifndef LINK_UART_TX
#define LINK_UART_TX 47
#endif
#ifndef LINK_RGB_LED
#define LINK_RGB_LED 48
#endif

constexpr int LinkUartRx = LINK_UART_RX;
constexpr int LinkUartTx = LINK_UART_TX;
constexpr int LinkRgbLed = LINK_RGB_LED;
constexpr bool LinkHasRgbLed = LinkRgbLed >= 0;
static_assert(LinkUartRx >= 0 && LinkUartTx >= 0 && LinkUartRx != LinkUartTx,
              "Use two distinct UART GPIOs");
static_assert(!LinkHasRgbLed || (LinkRgbLed != LinkUartRx && LinkRgbLed != LinkUartTx),
              "The RGB LED cannot share a UART GPIO");
