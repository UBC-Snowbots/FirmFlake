#include "main.h"

#include <comms.h>
#include <uart_stm32g0xx.h>

extern ADC_HandleTypeDef hadc1;
extern UART_HandleTypeDef huart1;

namespace {

constexpr float ADC_VREF = 3.3f;
constexpr float ADC_MAX = 4095.0f;
constexpr float SENSOR_VZERO = 1.65f;
constexpr float SENSOR_SENS = 0.050f;

/* UART Stuf */
void uart_msg_handler(const encoded_msg_t& encoded_message)
{
    msg_t message{};
    if (decode(&encoded_message, &message)) {
        switch (message.type) {
        case MSG_TYPE__HEARTBEAT:
            __NOP();
            break;
        default:
            break;
        }
    }
}

UartSTM32G0XX uart1(huart1, uart_msg_handler);

PDBData_t data_packet{};

uint32_t read_adc_channel(uint32_t channel)
{
    ADC_ChannelConfTypeDef config = {};
    static uint32_t previous_channel = ADC_CHANNEL_10;

    config.Channel = previous_channel;
    config.Rank = ADC_RANK_NONE;
    config.SamplingTime = ADC_SAMPLINGTIME_COMMON_1;
    if (HAL_ADC_ConfigChannel(&hadc1, &config) != HAL_OK) {
        Error_Handler();
    }

    config.Channel = channel;
    config.Rank = ADC_REGULAR_RANK_1;
    if (HAL_ADC_ConfigChannel(&hadc1, &config) != HAL_OK) {
        Error_Handler();
    }
    previous_channel = channel;

    // Start ADC conversion.
    if (HAL_ADC_Start(&hadc1) != HAL_OK) {
        Error_Handler();
    }
    // Wait for conversion to finish.
    if (HAL_ADC_PollForConversion(&hadc1, 100) != HAL_OK) {
        HAL_ADC_Stop(&hadc1);
        Error_Handler();
    }

    // Read the ADC value from PB2.
    const uint32_t value = HAL_ADC_GetValue(&hadc1);
    if (HAL_ADC_Stop(&hadc1) != HAL_OK) {
        Error_Handler();
    }

    return value;
}

} // namespace

extern "C" void USART1_IRQHandler(void)
{
    HAL_UART_IRQHandler(&huart1);
}

extern "C" void HAL_UART_RxCpltCallback(UART_HandleTypeDef* uart)
{
    if (uart->Instance == USART1) {
        uart1.rx_interrupt_callback();
    }
}

extern "C" void app_main(void)
{
    // Enable USART1 receive interrupts with preempt priority 3.
    HAL_NVIC_SetPriority(USART1_IRQn, 3, 0);
    HAL_NVIC_EnableIRQ(USART1_IRQn);
    __enable_irq();

    if (uart1.init() != UartStatus::OK) {
        Error_Handler();
    }
    comms_set_device_id(DEVICE_ID__PDB_5V);

    if (HAL_ADCEx_Calibration_Start(&hadc1) != HAL_OK) {
        Error_Handler();
    }

    for (;;) {
        uart1.process_rxbuf();
        // Convert the ADC reading into voltage.
        const uint32_t adc_value = read_adc_channel(ADC_CHANNEL_10);
        const float sensor_voltage = ((float)adc_value / ADC_MAX) * ADC_VREF;

        // Convert voltage into current (Amperes).
        const float current_a = (sensor_voltage - SENSOR_VZERO) / SENSOR_SENS;

        /* UART Ping Pong */ 
        msg_t message{};
        // PDBData_t data_packet;

        // Current 5V
        message.type = MSG_TYPE__PDB_DATA;
        data_packet.PDBDataType = PDB5V__Current_B5;
        data_packet.data = current_a;
        message.payload.pdb_data = data_packet; 
        UartStatus state = uart1.send_message(message);

        // TODO: make this a different function or a lambda
        // TODO: delete HAL delay and add voltage sensors  
        // TODO: configure ADCs with similar settings to PDB_24V (phenomenal readings!)

        // Update every 500 ms.
        HAL_Delay(500);
    }
}
