#pragma once
#include <cstddef>
#include <cstdint>
#include <atomic>
#include <array>

#include "uart_interface.h"
#include "stm32g4xx_hal.h"

// Fixed around interrupt-based reading for now 
constexpr size_t UART_RING_BUFFER_LENGTH = 512;

// Interrupt-to-main-loop receive buffer.
// Push from the receive interrupt only; pop from the main loop only.
template <std::size_t Capacity>
class UartRxBuffer {
    static_assert(Capacity >= 2, "Capacity must be at least 2");
    static_assert((Capacity & (Capacity - 1)) == 0,
                  "Capacity must be a power of two");

public:
    UartStatus push(uint8_t byte) noexcept {
        const uint32_t head = head_.load(std::memory_order_relaxed);
        const uint32_t next_head = (head + 1u) & kMask;

        if (next_head == tail_.load(std::memory_order_acquire)) {
            overflow_.store(true, std::memory_order_relaxed);
            return UartStatus::RX_QUEUE_FULL;
        }

        buffer_[head] = byte;
        head_.store(next_head, std::memory_order_release);
        return UartStatus::OK;
    }

    UartStatus pop(uint8_t& byte) noexcept {
        const uint32_t tail = tail_.load(std::memory_order_relaxed);

        if (tail == head_.load(std::memory_order_acquire)) {
            return UartStatus::RX_EMPTY;
        }

        byte = buffer_[tail];
        tail_.store((tail + 1u) & kMask, std::memory_order_release);
        return UartStatus::OK;
    }

    bool consume_overflow_flag() noexcept {
        return overflow_.exchange(false, std::memory_order_acq_rel);
    }

private:
    static constexpr uint32_t kMask = static_cast<uint32_t>(Capacity - 1);

    std::array<uint8_t, Capacity> buffer_{};
    std::atomic<uint32_t> head_{0};
    std::atomic<uint32_t> tail_{0};
    std::atomic<bool> overflow_{false};
};

class UartSTM32G4XX : public UartInterface {
    // UartSTM32GXX inherits from UartInterface, where the UartSTM32G4XX is the platform specific implementation 
    public:
        UartSTM32G4XX(UART_HandleTypeDef& handle, UartMessageHandler message_handler) 
            : handle_(handle) // assigns handle to handle_
        {
            set_message_handler(message_handler);
        }
        
        UartStatus init() override;
        UartStatus send(const uint8_t* data, size_t length) override;
        UartStatus read(uint8_t& byte) override;

        void rx_interrupt_callback();
    private:
        UART_HandleTypeDef& handle_;
        uint8_t rx_byte_; 

        UartRxBuffer<UART_RING_BUFFER_LENGTH> rx_ring_;
};

