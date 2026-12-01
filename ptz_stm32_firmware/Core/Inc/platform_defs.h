#pragma once
#include <stdint.h>
#include <stm32g4xx_hal.h>
//These should be injected via cmake...?
// Was keeping these as #define to refactor into cmake later, but in hindsight lets just keep it all in source code. Cmake layer will probably just be more confusing.


// FDCAN nominal bit timing, used by platform/stm32g4xx/Modules/can/can_stm32g4xx.cpp
// Bitrate = fdcan_kernel_clock / (prescaler * (1 + timeseg_1 + timeseg_2)).
// Depends on this board's FDCAN clock source (HSE, see Core/Src/stm32g4xx_hal_msp.cpp), so it can't be shared between boards.
//! this needs testing lololo
namespace platform {

    namespace can{
        inline FDCAN_GlobalTypeDef* const instance       = FDCAN1;
        inline constexpr uint32_t frame_format = FDCAN_FRAME_CLASSIC; // Classic, FD, and FD without bit rate switching. 


        // Normal CAN / Arbitration phase
        inline constexpr uint32_t nominal_prescaler          = 1;    // Clock prescaler
        inline constexpr uint32_t nominal_sync_jump_width    = 6;    // How many time quanta the controller can stretch/shrink to account for errors. Usually sjw = timeseg2
        inline constexpr uint32_t nominal_timeseg_1          = 35;
        inline constexpr uint32_t nominal_timeseg_2          = 12;

        // Data phase only
        inline constexpr uint32_t data_prescaler          = 1;
        inline constexpr uint32_t data_sync_jump_width    = 1;
        inline constexpr uint32_t data_timeseg_1          = 1;
        inline constexpr uint32_t data_timeseg_2          = 1;
    };


};
