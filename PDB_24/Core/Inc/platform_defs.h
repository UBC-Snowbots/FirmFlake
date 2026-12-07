#pragma once
#include <stdint.h>
#include <stm32g4xx_hal.h>
//These should be injected via cmake...?
// Was keeping these as #define to refactor into cmake later, but in hindsight lets just keep it all in source code. Cmake layer will probably just be more confusing.


// FDCAN nominal bit timing, used by platform/stm32g4xx/Modules/can/can_stm32g4xx.cpp
// Bitrate = fdcan_kernel_clock / (prescaler * (1 + timeseg_1 + timeseg_2)).
// Depends on this board's FDCAN clock source (PCLK1, see Core/Src/fdcan.c), so it can't be shared between boards.

namespace platform {

    namespace can{
        inline FDCAN_GlobalTypeDef* const instance       = FDCAN2;
        inline constexpr uint32_t frame_format = FDCAN_FRAME_CLASSIC; // Classic, FD, and FD without bit rate switching. 


        //TODO set timing params for PDB24V. helpful calculator: https://phryniszak.github.io/stm32g-fdcan/
        // PARAMs used: 16 Mhz, clock_divider1, 500kbit/s nominal can classic, 87.5% sampling point
        
        // Normal CAN / Arbitration phase
        inline constexpr uint32_t nominal_prescaler          = 2;    // Clock prescaler
        inline constexpr uint32_t nominal_sync_jump_width    = 2;    // How many time quanta the controller can stretch/shrink to account for errors. Usually sjw = timeseg2
        inline constexpr uint32_t nominal_timeseg_1          = 13;   
        inline constexpr uint32_t nominal_timeseg_2          = 2;

        // Data phase only
        inline constexpr uint32_t data_prescaler          = 1;    
        inline constexpr uint32_t data_sync_jump_width    = 1;    
        inline constexpr uint32_t data_timeseg_1          = 1;   
        inline constexpr uint32_t data_timeseg_2          = 1;
    };   


};