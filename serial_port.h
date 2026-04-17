/**
 * @file serial_port.h
 * @brief Simple serial port communication DLL interface
 */

#ifndef SERIAL_PORT_H
#define SERIAL_PORT_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#ifdef SERIAL_PORT_EXPORTS
    #define SERIAL_API __declspec(dllexport)
#else
    #define SERIAL_API __declspec(dllimport)
#endif

typedef void* SERIAL_HANDLE;

// Core functions
SERIAL_API SERIAL_HANDLE Serial_Create(void);
SERIAL_API void Serial_Destroy(SERIAL_HANDLE h);
SERIAL_API bool Serial_Open(SERIAL_HANDLE h, const char* portName);
SERIAL_API void Serial_Close(SERIAL_HANDLE h);
SERIAL_API bool Serial_IsConnected(SERIAL_HANDLE h);

// Basic I/O
SERIAL_API bool Serial_Write(SERIAL_HANDLE h, const uint8_t* data, int size);
SERIAL_API int Serial_Read(SERIAL_HANDLE h, uint8_t* buffer, int maxSize);
SERIAL_API bool Serial_SendPacket(SERIAL_HANDLE h, const uint8_t* data, int size);

// Hardware-specific commands
SERIAL_API bool Serial_WriteBinaryCommand(SERIAL_HANDLE h, uint8_t maskBoard1, uint8_t maskBoard2);
SERIAL_API bool Serial_ReadStatus(SERIAL_HANDLE h, uint8_t* board1Status, uint8_t* board2Status);

#ifdef __cplusplus
}
#endif

#endif // SERIAL_PORT_H