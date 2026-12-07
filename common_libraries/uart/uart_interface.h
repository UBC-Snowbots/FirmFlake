#pragma once
#include <cstddef>
#include <cstdint>

#include <comms.h>
#include <ring_buffer.h>

enum class UartStatus {
    OK, // operation succeeded 
    NOT_OK, // UART generally failed 
    RX_EMPTY, // no received byte available, buffer empty 
    RX_QUEUE_FULL, // no room for another received byte
    TX_BUSY, // transmitter is currently occupied
    TX_QUEUE_FULL, // no room for another transmission
    FRAME_ERROR // received frame is invalid. drop frame? 
};

using UartMessageHandler = void (*)(const encoded_msg_t& message);

class UartInterface {
public:
    /* Hardware Layer */

    // sets it to truly virtual, forcing a PLATFORM SPECIFIC implementation 
    virtual UartStatus init() = 0; 
    
    // Transmits an already-framed byte sequence. 
    virtual UartStatus send(const uint8_t* data, size_t length) = 0;

    // reads one received byte for polling impelmentation? consider changing this when dma/interrupting 
    virtual UartStatus read(uint8_t& byte) = 0; 



    /* Software layer */
    // processes data from read() and evokes message handler 
    UartStatus process_rxbuf();
    // msg_t -> evoke send
    UartStatus send_message(const msg_t& message);

    virtual ~UartInterface() = default;

protected:
    void dispatch(const encoded_msg_t& message) noexcept;
    void set_message_handler(UartMessageHandler message_handler) noexcept;

private:
    UartMessageHandler message_handler_;
    RingBuffer<COMMS_UART_MSG_SIZE> frame_buf_;
};