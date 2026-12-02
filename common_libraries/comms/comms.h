#pragma once

#ifdef __cplusplus
extern "C" {
#endif
#include "device_ids.h"
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>
#include <assert.h>   // static_assert (C11). Compile with -std=c11 or later.
// To be included by each device

static_assert(sizeof(float) == 4, "Comms requires 32-bit floats");

// Using Normal CAN
#define MAX_PAYLOAD_SIZE_BYTES_CAN 8u
// #define MAX_PAYLOAD_SIZE_BYTES_CANFD 64u

#define MAX_MESSAGE_PAYLOAD_SIZE_BYTES MAX_PAYLOAD_SIZE_BYTES_CAN
#define MAX_LARGE_MESSAGE_PAYLOAD_SIZE_BYTES 264u //Probably ignore if using regular CAN

// Don't touch these
#define COMMS_HEADER_SIZE_BYTES 4u
#define COMMS_RAW_MSG_SIZE      (COMMS_HEADER_SIZE_BYTES + MAX_MESSAGE_PAYLOAD_SIZE_BYTES)
#define COMMS_DEVICE_ID_MASK   0x1FFFu      // Mask to 13 bits
#define COMMS_DEVICE_ID_SHIFT  16u
#define COMMS_MSG_ID_MASK      0xFFFFu      // Mask to 16 bits
#define COMMS_CAN_EXT_ID_MASK  0x1FFFFFFFu  // Mask to 29 bits
#define COMMS_INVALID_DEVICE_ID 0x1FFFu     // Set as default. 

#define COMMS_CRC16_SIZE 2u
#define COMMS_UART_MSG_SIZE (1u + COMMS_RAW_MSG_SIZE + COMMS_CRC16_SIZE + 1u) // COBS overhead + that thing + delimiter

#define PING_RESERVED_1 0xBEEFu //idk
#define PING_RESERVED_2 0xABBAu //idk

// If you need an enum inside your message (oppossed to adding lots of message types)
// You can add them here.
enum HardwareErrorType {
    HARDWARE_ERROR_TYPE__UNKNOWN,
    HARDWARE_ERROR_TYPE__CONFIGURATION_ERROR, // Software can be changed to fix the problem, without needing to reflash firmware
    HARDWARE_ERROR_TYPE__INCORRECT_FIRMWARE_VERSION, // Firmware must be re flashed to fix the problem (some board is out of date)
    HARDWARE_ERROR_TYPE__PHYSICALLY_FUCKED, // Something physical broke (wires severed, part overheated) Usually hard to detect
};


/*
PDB enums:
? Software will need to match sender ID with the correct enum to interpret this data
*/
enum PDB24DataType {
    PDB24V__Voltage_Battery,
    PDB24V__Current_Chassis,
    PDB24V__Current_Arm,
    PDB24V__Current_Misc,
};

enum PDB18_12VDataType {
    PDB18_12V__Voltage_B18, // 18V Buck voltage 
    PDB18_12V__Current_B18, // 18V Buck current 
    PDB18_12V__Voltage_B12, // 12V Buck voltage 
    PDB18_12V__Current_B12, // 12V Buck current 
}; 


enum PDB5VDataType {
    PDB5V__Voltage_B5, // 5V Buck voltage 
    PDB5V__Current_B5, // 5V Buck current 
};


// Message structures
// Every payload must be no more than max payload size (currently 8 bytes)

typedef struct {
    uint32_t reserved_1;
    uint32_t reserved_2;
} Ping_t;

// Similar to ping
typedef struct {
    uint32_t timestamp_ms;
} HeartBeat_t;

typedef struct {
    uint8_t led_panel_index;
    float panel_percent;
    bool is_response; // A response is the LED controller responding with the currently set value
} LedPanelCMD_t;

typedef struct {
    uint8_t led_panel_index;
    float panel_percent;
} LedPanelFeedback_t;

typedef struct {
    uint8_t error_type;
    uint8_t info;
} HardwareError_t;

typedef struct {
    float vel_tilt;
    float vel_pan;
    // Thats all we got rn, open loop control
} PTZVelCmd_t;

typedef struct {
    float curr_vel_tilt;
    float curr_vel_pan;
    // Thats all we got rn, open loop control
} PTZFeedback_t;

typedef struct {
    float lin_vel_mps;
    float ang_vel_degps;
} MiniRoverVelCmd_t;

typedef struct {
    uint8_t PDBDataType;
    float voltage;
} PDBData_t;

//TODO: add PDB status struct 

 //** ADD NEW MESSAGE TYPEDEFS ABOVE THIS LINE
typedef union {
    Ping_t          ping;
    HeartBeat_t     heartbeat;
    LedPanelCMD_t   led_panel_cmd;
    LedPanelFeedback_t led_panel_feedback;
    HardwareError_t     hardware_error;
    PTZVelCmd_t         ptz_vel_cmd;
    PTZFeedback_t       ptz_feedback;
    MiniRoverVelCmd_t   mini_rover_velcmd;
    PDBData_t           pdb_data;

    //* THEN ADD YOUR MESSAGE TYPEDEF TO THIS UNION
} Payload_t;

// C friendly comms helper functions
typedef struct msg_t
{
    uint16_t sender_id; // Only used when decoding messages, ignored when encoding
    uint16_t type;
    Payload_t payload;
} msg_t;

// Why are encoded msg and can msg two different structs? -> in case we want to have big encoded messages and send them over multile can messages
// Currently, they are the same.
typedef struct encoded_msg_t
{
    uint32_t id;
    uint8_t  payload_len;
    uint8_t payload[MAX_MESSAGE_PAYLOAD_SIZE_BYTES];
} encoded_msg_t;

typedef struct can_msg_t
{
    uint32_t id; // extended IDs
    uint8_t payload_len; // length of payload (0 ... MAX_MESSAGE_PAYLOAD_SIZE_BYTES)
    uint8_t payload[MAX_MESSAGE_PAYLOAD_SIZE_BYTES];
} can_msg_t;

typedef enum {
    MSG_TYPE__UNKNOWN, // 0 INDEX IS RESERVED, DO NOT USE
    MSG_TYPE__PING, // Just to ping a device. If the device has any lights, maybe this would make them flash
    MSG_TYPE__HEARTBEAT,
    MSG_TYPE__SET_LED_PWM,
    MSG_TYPE__HARDWARE_ERROR, // Not really used rn
    MSG_TYPE__LED_PANEL_FEEDBACK,
    MSG_TYPE__PTZ_VEL_CMD,
    MSG_TYPE__PTZ_FEEDBACK,
    MSG_TYPE__MINI_ROVER_VEL_CMD,
    MSG_TYPE__PDB_DATA,

    //* ADD YOUR MESSAGE NAME HERE, FOLLOWING THE NAMING PATTERN
    NUM_MSG_TYPES
} msg_type_t;

uint32_t pack_id(uint16_t device_id, uint16_t type);
uint16_t id_device(uint32_t id);
uint16_t id_type(uint32_t id);

void     comms_set_device_id(uint16_t device_id);
uint16_t comms_get_device_id(void);

/**
* @brief Packages message with opener, message ID, and payload
*/
bool encode(const msg_t* msg_in, encoded_msg_t* encoded_msg_out);
/**
* @brief Extracts msg 
* @param encoded_msg_in the encoded msg recieved
* @param msg_out the decoded/extracted msg in format msg_t 
*/
bool decode(const encoded_msg_t* encoded_msg_in, msg_t* msg_out);

bool convert_to_can  (const encoded_msg_t* in, can_msg_t* out);
bool convert_from_can(const can_msg_t* in, encoded_msg_t* out);

/**
* @brief Converts an encoded message (struct) into a zero-padded frame
* 
* Use this when not using CAN to get byte layout from struct form 
* 
* @param[in] in encoded message to convert
* @param[out] raw_out buffer thats recieving the raw frame
* @pre raw_out points to a buffer big enough 
 */
bool convert_to_raw  (const encoded_msg_t* in, uint8_t* raw_out);
/** 
 * @brief Reconstructs an encoded message from a raw frame.  
*/
bool convert_from_raw(const uint8_t* raw_in, encoded_msg_t* out);
// ?Undefined
bool len_to_dlc(const uint8_t len, uint32_t* dlc_out);
// ?Undefined 
bool dlc_to_len(const uint32_t dlc, uint8_t* len_out);

size_t getCOBSBufferSize(size_t input_size, bool with_trailing_zero);

/**
* @brief Encode a buffer of bytes using COBS (UART framing), 
*        Use after attaching CRC-16. Good to send over uart after calling this one
* @note This implementation should be able to support packets up to 254 bytes 
* @param data Pointer to input data to encode 
* @param length length of the input data 
* @param buffer Pointer to output buffer
* @retval number of bytes written to the output buffer 
*/
size_t encodeCOBS(const void *data, size_t length, uint8_t *buffer);

/**
* @brief decode buffer of bytes using COBS, only rly decides if a frame is valid or nah 
* @param buffer Pointer to encoded bytes 
* @param data Pointer to decoded output data 
* @param length Number of bytes to decode 
* @retval number of bytes written to output buffer 
*/
size_t decodeCOBS(const uint8_t* buffer, size_t length, void* data);

/**
 * @brief converts an encoded messsage (struct) to shit u can put directly onto UART
 * @retval len of fully uart framed message 
 */
size_t convert_to_uart(const encoded_msg_t* inptr, size_t len, uint8_t* outptr);
/**
 * @brief converts raw UART stuff back into an encoded message 
 * @note you should call this function that passes a buffer within two COBS delimters (0x00)
 * @returns true if passed CRC16 and msg updated, false otherwise 
 */
bool convert_from_uart(const uint8_t* inptr, size_t len, encoded_msg_t* outptr);

#ifdef __cplusplus
}
#endif
