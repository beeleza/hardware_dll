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
#include <mutex>
#include <memory>
#include <atomic>
#include <vector>
#include <algorithm>

#ifdef _DEBUG
#include <stdio.h>
#endif

class SerialLogger {
public:
    static void Log(const char* msg, int errorCode = 0) {
#ifdef _DEBUG
        char buf[256];
        if (errorCode > 0) {
           _snprintf_s(buf, sizeof(buf), "[SERIAL] %s (err=%d)", msg, errorCode);
        } else {
            _snprintf_s(buf, sizeof(buf), "[SERIAL] %s", msg);
        }
        OutputDebugStringA(buf);
#endif
    }
};

class SerialPortImpl
{
private:
    HANDLE m_hSerial;
    bool m_connected;
    std::string m_portName;
    std::mutex m_mutex;
    int m_readTimeoutMs;
    int m_writeDelayMs;
    int m_maxRetryAttempts;

    void ClearBuffers() {
        if (m_hSerial != INVALID_HANDLE_VALUE) {
            PurgeComm(m_hSerial, PURGE_RXCLEAR | PURGE_TXCLEAR);
        }
    }

    // Internal write — caller must hold m_mutex
    bool WriteInternal(const uint8_t* data, int size) {
        if (!m_connected || !data || size <= 0) {
            return false;
        }
        DWORD bytesWritten;
        BOOL result = WriteFile(m_hSerial, data, static_cast<DWORD>(size), &bytesWritten, NULL);
        if (!result) {
            SerialLogger::Log("WriteFile failed", GetLastError());
            return false;
        }
        if (bytesWritten != static_cast<DWORD>(size)) {
            SerialLogger::Log("WriteFile incomplete");
            return false;
        }
        return true;
    }

    // Internal read — caller must hold m_mutex
    int ReadInternal(uint8_t* buffer, int maxSize) {
        if (!m_connected || !buffer || maxSize <= 0) {
            return -1;
        }
        DWORD bytesRead;
        BOOL result = ReadFile(m_hSerial, buffer, static_cast<DWORD>(maxSize), &bytesRead, NULL);
        if (!result) {
            DWORD err = GetLastError();
            if (err != ERROR_TIMEOUT) {
                SerialLogger::Log("ReadFile failed", err);
            }
            return -1;
        }
        return static_cast<int>(bytesRead);
    }

    // Internal close — caller must hold m_mutex
    void CloseInternal() {
        if (m_connected && m_hSerial != INVALID_HANDLE_VALUE) {
            CloseHandle(m_hSerial);
            m_hSerial = INVALID_HANDLE_VALUE;
        }
        m_connected = false;
        m_portName.clear();
    }

    bool SetTimeoutsInternal() {
        COMMTIMEOUTS timeouts = {0};
        timeouts.ReadIntervalTimeout = std::max(10, m_readTimeoutMs / 10);
        timeouts.ReadTotalTimeoutConstant = m_readTimeoutMs;
        timeouts.ReadTotalTimeoutMultiplier = 2;
        timeouts.WriteTotalTimeoutConstant = m_readTimeoutMs;
        timeouts.WriteTotalTimeoutMultiplier = 2;

        if (!SetCommTimeouts(m_hSerial, &timeouts)) {
            SerialLogger::Log("SetCommTimeouts failed", GetLastError());
            return false;
        }
        return true;
    }

public:
    SerialPortImpl()
        : m_hSerial(INVALID_HANDLE_VALUE)
        , m_connected(false)
        , m_readTimeoutMs(500)
        , m_writeDelayMs(50)
        , m_maxRetryAttempts(10)
    {}

    ~SerialPortImpl() {
        Close();
    }

    void SetTimeouts(int readMs, int writeDelayMs, int maxRetries) {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_readTimeoutMs = std::max(100, std::min(10000, readMs));
        m_writeDelayMs = std::max(10, std::min(1000, writeDelayMs));
        m_maxRetryAttempts = std::max(1, std::min(50, maxRetries));
        if (m_connected) {
            SetTimeoutsInternal();
        }
    }

    bool Open(const char* portName) {
        std::lock_guard<std::mutex> lock(m_mutex);

        if (m_connected) {
            CloseInternal();
        }

        if (!portName || strlen(portName) == 0) {
            SerialLogger::Log("Open: invalid port name");
            return false;
        }

        std::string fullPortName = "\\\\.\\";
        fullPortName += portName;

        SerialLogger::Log(("Opening: " + fullPortName).c_str());

        m_hSerial = CreateFileA(
            fullPortName.c_str(),
            GENERIC_READ | GENERIC_WRITE,
            0,
            NULL,
            OPEN_EXISTING,
            FILE_ATTRIBUTE_NORMAL,
            NULL);

        if (m_hSerial == INVALID_HANDLE_VALUE) {
            SerialLogger::Log("CreateFile failed", GetLastError());
            return false;
        }

        DCB dcb = {0};
        dcb.DCBlength = sizeof(DCB);

        if (!GetCommState(m_hSerial, &dcb)) {
            SerialLogger::Log("GetCommState failed", GetLastError());
            CloseHandle(m_hSerial);
            m_hSerial = INVALID_HANDLE_VALUE;
            return false;
        }

        SecureZeroMemory(&dcb, sizeof(DCB));
        dcb.DCBlength = sizeof(DCB);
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
            SerialLogger::Log("SetCommState failed", GetLastError());
            CloseHandle(m_hSerial);
            m_hSerial = INVALID_HANDLE_VALUE;
            return false;
        }

        if (!SetTimeoutsInternal()) {
            CloseHandle(m_hSerial);
            m_hSerial = INVALID_HANDLE_VALUE;
            return false;
        }

        ClearBuffers();

        m_connected = true;
        m_portName = portName;
        SerialLogger::Log("Port opened successfully");
        return true;
    }

    void Close() {
        std::lock_guard<std::mutex> lock(m_mutex);
        CloseInternal();
    }

    bool IsConnected() const {
        std::lock_guard<std::mutex> lock(const_cast<std::mutex&>(m_mutex));
        return m_connected && (m_hSerial != INVALID_HANDLE_VALUE);
    }

    bool Write(const uint8_t* data, int size) {
        std::lock_guard<std::mutex> lock(m_mutex);
        return WriteInternal(data, size);
    }

    int Read(uint8_t* buffer, int maxSize) {
        std::lock_guard<std::mutex> lock(m_mutex);
        return ReadInternal(buffer, maxSize);
    }

    bool SendPacket(const uint8_t* data, int size) {
        std::lock_guard<std::mutex> lock(m_mutex);

        if (!m_connected) {
            return false;
        }

        ClearBuffers();
        return WriteInternal(data, size);
    }

    bool WriteBinaryCommand(uint8_t maskBoard1, uint8_t maskBoard2) {
        int delayMs;
        {
            std::lock_guard<std::mutex> lock(m_mutex);

            if (!m_connected) {
                return false;
            }

            uint8_t packet[6] = {0x31, 0x40, maskBoard1, maskBoard2, 0x00, 0x00};

            ClearBuffers();

            if (!WriteInternal(packet, sizeof(packet))) {
                return false;
            }

            delayMs = m_writeDelayMs;
        } // lock released before sleep

        std::this_thread::sleep_for(std::chrono::milliseconds(delayMs));
        return true;
    }

    bool ReadStatus(uint8_t* board1Status, uint8_t* board2Status, int expectedBytes = 6) {
        if (!board1Status || !board2Status) {
            return false;
        }

        expectedBytes = std::max(1, std::min(64, expectedBytes));

        int delayMs;
        int maxRetries;

        // Send command, then release lock before the read retry loop
        {
            std::lock_guard<std::mutex> lock(m_mutex);

            if (!m_connected) {
                return false;
            }

            uint8_t command[6] = {0x31, 0x3F, 0x30, 0x30, 0x30, 0x30};
            ClearBuffers();

            if (!WriteInternal(command, sizeof(command))) {
                return false;
            }

            delayMs = m_writeDelayMs;
            maxRetries = m_maxRetryAttempts;
        }

        std::vector<uint8_t> response(expectedBytes);
        int totalBytes = 0;
        int attempts = 0;

        while (totalBytes < expectedBytes && attempts < maxRetries) {
            {
                std::lock_guard<std::mutex> lock(m_mutex);
                if (!m_connected) {
                    return false;
                }
                int bytesRead = ReadInternal(response.data() + totalBytes, expectedBytes - totalBytes);
                if (bytesRead > 0) {
                    totalBytes += bytesRead;
                }
            }
            attempts++;
            if (totalBytes < expectedBytes) {
                std::this_thread::sleep_for(std::chrono::milliseconds(delayMs));
            }
        }

        if (totalBytes >= 6 && response[0] == 0x31 && response[1] == 0x3F) {
            *board1Status = response[4];
            *board2Status = response[5];
            return true;
        }

        SerialLogger::Log("ReadStatus: invalid response");
        return false;
    }

    const std::string& GetPortName() const {
        return m_portName;
    }
};

// C interface implementation

SERIAL_API SERIAL_HANDLE Serial_Create(void) {
    try {
        std::unique_ptr<SerialPortImpl> port(new (std::nothrow) SerialPortImpl());
        if (!port) {
            SerialLogger::Log("Serial_Create: allocation failed");
            return nullptr;
        }
        return static_cast<SERIAL_HANDLE>(port.release());
    } catch (...) {
        SerialLogger::Log("Serial_Create: exception");
        return nullptr;
    }
}

SERIAL_API void Serial_Destroy(SERIAL_HANDLE h) {
    if (h) {
        std::unique_ptr<SerialPortImpl> port(static_cast<SerialPortImpl*>(h));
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
    if (!h || !data || size <= 0 || size > 65536) {
        return false;
    }
    SerialPortImpl* port = static_cast<SerialPortImpl*>(h);
    return port->Write(data, size);
}

SERIAL_API int Serial_Read(SERIAL_HANDLE h, uint8_t* buffer, int maxSize) {
    if (!h || !buffer || maxSize <= 0 || maxSize > 65536) {
        return -1;
    }
    SerialPortImpl* port = static_cast<SerialPortImpl*>(h);
    return port->Read(buffer, maxSize);
}

SERIAL_API bool Serial_SendPacket(SERIAL_HANDLE h, const uint8_t* data, int size) {
    if (!h || !data || size <= 0 || size > 65536) {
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
    if (!h || !board1Status || !board2Status) {
        return false;
    }
    SerialPortImpl* port = static_cast<SerialPortImpl*>(h);
    return port->ReadStatus(board1Status, board2Status);
}
