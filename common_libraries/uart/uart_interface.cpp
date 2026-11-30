#include "uart_interface.h"

UartStatus UartInterface::process_rxbuf() {
    for (;;) {
        uint8_t byte = 0;
        UartStatus status = read(byte);

        if (status == UartStatus::RX_EMPTY) {
            return UartStatus::OK;
        }
        if (status != UartStatus::OK) {
            return status;
        }

        frame_buf_.push_overwrite(byte);

        if (byte == 0x00) {
            const size_t frame_length = frame_buf_.size();
            if (frame_length > 0 && frame_length <= COMMS_UART_MSG_SIZE) {
                uint8_t raw_frame[COMMS_UART_MSG_SIZE]{};
                frame_buf_.copy_to(raw_frame, COMMS_UART_MSG_SIZE);

                encoded_msg_t encoded{};
                if (convert_from_uart(raw_frame, frame_length, &encoded)) {
                    msg_t message{};
                    if (decode(&encoded, &message)) {
                        dispatch(message);
                    }
                }
            }
            frame_buf_.clear();
        }
    }
}

UartStatus UartInterface::send_message(const msg_t& message) {
    encoded_msg_t encoded{};
    if (!encode(&message, &encoded)) {
        return UartStatus::NOT_OK;
    }

    uint8_t uart_frame[COMMS_UART_MSG_SIZE]{};
    const size_t frame_length = convert_to_uart(
        &encoded, sizeof(uart_frame), uart_frame);

    if (frame_length == 0 || frame_length > sizeof(uart_frame)) {
        return UartStatus::NOT_OK;
    }

    return send(uart_frame, frame_length);
}

void UartInterface::dispatch(const msg_t& message) noexcept {
    if (message_handler_ != nullptr) {
        message_handler_(message);
    }
}

void UartInterface::set_message_handler(UartMessageHandler message_handler) noexcept {
    message_handler_ = message_handler;
}
