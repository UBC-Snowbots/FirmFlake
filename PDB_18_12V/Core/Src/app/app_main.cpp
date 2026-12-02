#include "main.h"

#include <cstdio>
#include <cstring>

#include <comms.h>
#include <uart_stm32g0xx.h>

extern ADC_HandleTypeDef hadc1;
extern UART_HandleTypeDef huart1;

constexpr float ADC_VREF = 3.3f;
constexpr float ADC_MAX = 4095.0f;
constexpr float SENSOR_VZERO = 1.65f;
constexpr float SENSOR_SENS = 0.050f;


/* UART Stuff */
void uart_msg_handler(const encoded_msg_t& encoded_message) {
  // balls 
  msg_t message{};
  if (decode(&encoded_message, &message)){
    switch (message.type) {
      case(MSG_TYPE__HEARTBEAT): {
        __NOP(); // put heartbeat here
      }
    }
  }
}

UartSTM32G0XX uart1(huart1, uart_msg_handler);


uint32_t read_adc_channel(uint32_t channel)
{
    ADC_ChannelConfTypeDef config = {};
    static uint32_t previous_channel = ADC_CHANNEL_2;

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

    if (HAL_ADC_Start(&hadc1) != HAL_OK) {
        Error_Handler();
    }
    if (HAL_ADC_PollForConversion(&hadc1, 100) != HAL_OK) {
        HAL_ADC_Stop(&hadc1);
        Error_Handler();
    }

    const uint32_t value = HAL_ADC_GetValue(&hadc1);
    if (HAL_ADC_Stop(&hadc1) != HAL_OK) {
        Error_Handler();
    }

    return value;
}

void send_heartbeat()
{
    msg_t message = {};
    message.type = MSG_TYPE__HEARTBEAT;
    message.payload.heartbeat.timestamp_ms = HAL_GetTick();
    uart1.send_message(message);
}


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
    HAL_NVIC_SetPriority(USART1_IRQn, 3, 0);
    HAL_NVIC_EnableIRQ(USART1_IRQn);
    __enable_irq();

    if (uart1.init() != UartStatus::OK) {
        Error_Handler();
    }
    comms_set_device_id(DEVICE_ID__PDB_18_12V);

    if (HAL_ADCEx_Calibration_Start(&hadc1) != HAL_OK) {
        Error_Handler();
    }

    for (;;) {
        uart1.process_rxbuf();
        // send_heartbeat();

        const uint32_t adc_18v = read_adc_channel(ADC_CHANNEL_10);
        const uint32_t adc_12v = read_adc_channel(ADC_CHANNEL_4);

        const float voltage_18v = ((float)adc_18v / ADC_MAX) * ADC_VREF;
        const float voltage_12v = ((float)adc_12v / ADC_MAX) * ADC_VREF;
        const int32_t current_18v_ma = (int32_t)(
            ((voltage_18v - SENSOR_VZERO) / SENSOR_SENS) * 1000.0f);
        const int32_t current_12v_ma = (int32_t)(
            ((voltage_12v - SENSOR_VZERO) / SENSOR_SENS) * 1000.0f);
        
        const float current_18v = (voltage_18v - SENSOR_VZERO) / SENSOR_SENS;
        const float current_12v = (voltage_12v - SENSOR_VZERO) / SENSOR_SENS;

        /* UART Ping Pong */ 
        msg_t message{};
        PDBData_t data_packet;

        // Current 18V
        message.type = MSG_TYPE__PDB_DATA;
        data_packet.PDBDataType = PDB18_12V__Current_B18;
        data_packet.data = current_18v; 
        message.payload.pdb_data = data_packet; 
        uart1.send_message(message);
        
        // Current 12V
        message.type = MSG_TYPE__PDB_DATA;
        data_packet.PDBDataType = PDB18_12V__Current_B12;
        data_packet.data = current_12v;
        message.payload.pdb_data = data_packet; 
        uart1.send_message(message);
        
        // TODO: make the UART stuff lambda or a different function entirely 
        // TODO: delete HAL delay and add voltage sensors  
        // TODO: configure ADCs with similar settings to PDB_24V (phenomenal readings!)
        HAL_Delay(500);
    }
}
