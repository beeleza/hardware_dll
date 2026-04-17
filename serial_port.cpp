/**
 * @file serial_port.cpp
 * @brief Simple serial port communication DLL implementation
 */

#define SERIAL_PORT_EXPORTS
#include "serial_port.h"

#include <windows.h>
#include <string>
#include <cstring>
#include <thread>
#include <chrono>

class SerialPortImpl
{
private:
    HANDLE m_hSerial;
    bool m_connected;
    std::string m_portName;

public:
    SerialPortImpl() : m_hSerial(INVALID_HANDLE_VALUE), m_connected(false) {}
    
    ~SerialPortImpl() {
        Close();
    }

    bool Open(const char* portName) {
        if (m_connected) {
            Close();
        }

        std::string fullPortName = "\\\\.\\";
        fullPortName += portName;

        m_hSerial = CreateFileA(
            fullPortName.c_str(),
            GENERIC_READ | GENERIC_WRITE,
            0,
            NULL,
            OPEN_EXISTING,
            FILE_ATTRIBUTE_NORMAL,
            NULL);

        if (m_hSerial == INVALID_HANDLE_VALUE) {
            return false;
        }

        DCB dcb = {0};
        dcb.DCBlength = sizeof(DCB);

        if (!GetCommState(m_hSerial, &dcb)) {
            CloseHandle(m_hSerial);
            m_hSerial = INVALID_HANDLE_VALUE;
            return false;
        }

        // Apply configuration
        dcb.BaudRate = 38400;
        dcb.ByteSize = 8;
        dcb.StopBits = ONESTOPBIT;
        dcb.Parity = NOPARITY;
        dcb.fDtrControl = DTR_CONTROL_ENABLE;
        dcb.fRtsControl = RTS_CONTROL_ENABLE;
        dcb.fOutxCtsFlow = FALSE;
        dcb.fOutxDsrFlow = FALSE;
        dcb.fDsrSensitivity = FALSE;
        dcb.fTXContinueOnXoff = FALSE;
        dcb.fOutX = FALSE;
        dcb.fInX = FALSE;

        if (!SetCommState(m_hSerial, &dcb)) {
            CloseHandle(m_hSerial);
            m_hSerial = INVALID_HANDLE_VALUE;
            return false;
        }

        // Configure timeouts - 500ms total timeout
        COMMTIMEOUTS timeouts = {0};
        timeouts.ReadIntervalTimeout = 50;
        timeouts.ReadTotalTimeoutConstant = 500;
        timeouts.ReadTotalTimeoutMultiplier = 10;
        timeouts.WriteTotalTimeoutConstant = 500;
        timeouts.WriteTotalTimeoutMultiplier = 10;

        if (!SetCommTimeouts(m_hSerial, &timeouts)) {
            CloseHandle(m_hSerial);
            m_hSerial = INVALID_HANDLE_VALUE;
            return false;
        }

        PurgeComm(m_hSerial, PURGE_RXCLEAR | PURGE_TXCLEAR);

        m_connected = true;
        m_portName = portName;
        return true;
    }

    void Close() {
        if (m_connected && m_hSerial != INVALID_HANDLE_VALUE) {
            CloseHandle(m_hSerial);
            m_hSerial = INVALID_HANDLE_VALUE;
        }
        m_connected = false;
        m_portName.clear();
    }

    bool IsConnected() const {
        return m_connected && (m_hSerial != INVALID_HANDLE_VALUE);
    }

    bool Write(const uint8_t* data, int size) {
        if (!IsConnected() || !data || size <= 0) {
            return false;
        }

        DWORD bytesWritten;
        BOOL result = WriteFile(
            m_hSerial,
            data,
            static_cast<DWORD>(size),
            &bytesWritten,
            NULL);

        return (result && (bytesWritten == static_cast<DWORD>(size)));
    }

    int Read(uint8_t* buffer, int maxSize) {
        if (!IsConnected() || !buffer || maxSize <= 0) {
            return -1;
        }

        DWORD bytesRead;
        BOOL result = ReadFile(
            m_hSerial,
            buffer,
            static_cast<DWORD>(maxSize),
            &bytesRead,
            NULL);

        if (!result) {
            return -1;
        }

        return static_cast<int>(bytesRead);
    }

    bool SendPacket(const uint8_t* data, int size) {
        if (!IsConnected()) {
            return false;
        }

        PurgeComm(m_hSerial, PURGE_RXCLEAR | PURGE_TXCLEAR);
        return Write(data, size);
    }

    bool WriteBinaryCommand(uint8_t maskBoard1, uint8_t maskBoard2) {
        if (!IsConnected()) {
            return false;
        }

        uint8_t packet[6] = {0x31, 0x40, maskBoard1, maskBoard2, 0x00, 0x00}; // "1@" in hex
        
        PurgeComm(m_hSerial, PURGE_RXCLEAR | PURGE_TXCLEAR);
        
        if (!Write(packet, sizeof(packet))) {
            return false;
        }

        // Small delay to allow hardware processing
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        return true;
    }

    bool ReadStatus(uint8_t* board1Status, uint8_t* board2Status) {
        if (!IsConnected() || !board1Status || !board2Status) {
            return false;
        }

        uint8_t command[6] = {0x31, 0x3F, 0x30, 0x30, 0x30, 0x30}; // "1?0000" in hex
        
        PurgeComm(m_hSerial, PURGE_RXCLEAR | PURGE_TXCLEAR);
        
        if (!Write(command, sizeof(command))) {
            return false;
        }

        // Wait for response
        uint8_t response[6];
        int bytesRead = 0;
        int totalBytes = 0;
        int attempts = 0;
        
        while (totalBytes < 6 && attempts < 10) {
            bytesRead = Read(response + totalBytes, 6 - totalBytes);
            if (bytesRead > 0) {
                totalBytes += bytesRead;
            }
            attempts++;
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }

        if (totalBytes == 6 && response[0] == 0x31 && response[1] == 0x3F) {
            *board1Status = response[2];
            *board2Status = response[3];
            return true;
        }

        return false;
    }

    const std::string& GetPortName() const {
        return m_portName;
    }
};

// C interface implementation

SERIAL_API SERIAL_HANDLE Serial_Create(void) {
    try {
        SerialPortImpl* port = new SerialPortImpl();
        return static_cast<SERIAL_HANDLE>(port);
    } catch (...) {
        return NULL;
    }
}

SERIAL_API void Serial_Destroy(SERIAL_HANDLE h) {
    if (h) {
        SerialPortImpl* port = static_cast<SerialPortImpl*>(h);
        delete port;
    }
}

SERIAL_API bool Serial_Open(SERIAL_HANDLE h, const char* portName) {
    if (!h || !portName) {
        return false;
    }
    SerialPortImpl* port = static_cast<SerialPortImpl*>(h);
    return port->Open(portName);
}

SERIAL_API void Serial_Close(SERIAL_HANDLE h) {
    if (h) {
        SerialPortImpl* port = static_cast<SerialPortImpl*>(h);
        port->Close();
    }
}

SERIAL_API bool Serial_IsConnected(SERIAL_HANDLE h) {
    if (!h) {
        return false;
    }
    SerialPortImpl* port = static_cast<SerialPortImpl*>(h);
    return port->IsConnected();
}

SERIAL_API bool Serial_Write(SERIAL_HANDLE h, const uint8_t* data, int size) {
    if (!h || !data || size <= 0) {
        return false;
    }
    SerialPortImpl* port = static_cast<SerialPortImpl*>(h);
    return port->Write(data, size);
}

SERIAL_API int Serial_Read(SERIAL_HANDLE h, uint8_t* buffer, int maxSize) {
    if (!h || !buffer || maxSize <= 0) {
        return -1;
    }
    SerialPortImpl* port = static_cast<SerialPortImpl*>(h);
    return port->Read(buffer, maxSize);
}

SERIAL_API bool Serial_SendPacket(SERIAL_HANDLE h, const uint8_t* data, int size) {
    if (!h || !data || size <= 0) {
        return false;
    }
    SerialPortImpl* port = static_cast<SerialPortImpl*>(h);
    return port->SendPacket(data, size);
}

SERIAL_API bool Serial_WriteBinaryCommand(SERIAL_HANDLE h, uint8_t maskBoard1, uint8_t maskBoard2) {
    if (!h) {
        return false;
    }
    SerialPortImpl* port = static_cast<SerialPortImpl*>(h);
    return port->WriteBinaryCommand(maskBoard1, maskBoard2);
}

SERIAL_API bool Serial_ReadStatus(SERIAL_HANDLE h, uint8_t* board1Status, uint8_t* board2Status) {
    if (!h) {
        return false;
    }
    SerialPortImpl* port = static_cast<SerialPortImpl*>(h);
    return port->ReadStatus(board1Status, board2Status);
}