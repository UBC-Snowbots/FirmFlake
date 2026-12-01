#include "uart_stm32g0xx.h"
// #include <platform_defs.h> 

// only arms UART IT, actual UART init should be done through cubemx
UartStatus UartSTM32G0XX::init() {
    handle_.Init.BaudRate = 115200; // 115200 is a pre standard speed 
    /*
    // Configures UART for 8N1 operation without hardware flow control. 
    handle_.Init.WordLength = UART_WORDLENGTH_8B; // 
    handle_.Init.StopBits = UART_STOPBITS_1;
    handle_.Init.Parity = UART_PARITY_NONE;
    handle_.Init.Mode = UART_MODE_TX_RX;
    handle_.Init.HwFlowCtl = UART_HWCONTROL_NONE; // if u want 2 extra wires (RTS/CTS) 
    handle_.Init.OverSampling = UART_OVERSAMPLING_16;  
    handle_.Init.OneBitSampling = UART_ONE_BIT_SAMPLE_DISABLE; // uses 3 bit sampling, more robust
    handle_.Init.ClockPrescaler = UART_PRESCALER_DIV1; // ! might want to look into if locking this in is safe 
    handle_.AdvancedInit.AdvFeatureInit = UART_ADVFEATURE_NO_INIT; // random UART features like TX/RX auto baud detection

    // use HAL init
    if (HAL_UART_Init(&handle_) != HAL_OK)
        return UartStatus::NOT_OK;
    */
    
    if (HAL_UART_Receive_IT(&handle_, &rx_byte_, 1) != HAL_OK) 
        return UartStatus::NOT_OK;

    return UartStatus::OK;
}

// ------------ Receive -------------
UartStatus UartSTM32G0XX::read(uint8_t& byte) {
    return rx_ring_.pop(byte);
}


// ! double check this is okay. 
void UartSTM32G0XX::rx_interrupt_callback()
{
    rx_ring_.push(rx_byte_);
    HAL_UART_Receive_IT(&handle_, &rx_byte_, 1);
}

// ------------- UART Send ----------------
/*
TODO: implement IT-based transmit 
*/
UartStatus UartSTM32G0XX::send(const uint8_t* data, size_t length) {
    HAL_StatusTypeDef HALStatus; 
    HALStatus = HAL_UART_Transmit(&handle_, data, length, HAL_TIMEOUT);

    if (HALStatus != HAL_OK)
        return UartStatus::NOT_OK;

    return UartStatus::OK;
}
