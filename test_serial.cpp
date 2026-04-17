/**
 * @file test_serial.cpp
 * @brief Test program for serial port DLL
 */

#include "serial_port.h"
#include <iostream>
#include <string>
#include <thread>
#include <chrono>
#include <iomanip>

void printHex(const uint8_t* data, int size) {
    for (int i = 0; i < size; i++) {
        std::cout << std::hex << std::uppercase << std::setw(2) << std::setfill('0') 
                  << static_cast<int>(data[i]) << " ";
    }
    std::cout << std::dec << std::endl;
}

void printBinary(uint8_t value) {
    for (int i = 7; i >= 0; i--) {
        std::cout << ((value >> i) & 1);
    }
}

int main() {
    std::cout << "Serial Port DLL Test Program" << std::endl;
    std::cout << "=============================" << std::endl;

    // Create serial port instance
    SERIAL_HANDLE hSerial = Serial_Create();
    if (!hSerial) {
        std::cerr << "Failed to create serial handle!" << std::endl;
        return 1;
    }

    // Get port name from user
    std::string portName;
    std::cout << "Enter COM port (e.g., COM3): ";
    std::getline(std::cin, portName);

    // Open port
    std::cout << "Opening " << portName << "... ";
    if (!Serial_Open(hSerial, portName.c_str())) {
        std::cerr << "Failed!" << std::endl;
        Serial_Destroy(hSerial);
        return 1;
    }
    std::cout << "OK!" << std::endl;

    // Test menu
    bool running = true;
    while (running) {
        std::cout << "\n--- Menu ---" << std::endl;
        std::cout << "1. Read hardware status" << std::endl;
        std::cout << "2. Control LEDs (Board 1)" << std::endl;
        std::cout << "3. Control LEDs (Board 2)" << std::endl;
        std::cout << "4. Send custom packet" << std::endl;
        std::cout << "5. Exit" << std::endl;
        std::cout << "Choice: ";

        int choice;
        std::cin >> choice;
        std::cin.ignore();

        switch (choice) {
            case 1: {
                std::cout << "\nReading hardware status..." << std::endl;
                uint8_t board1Status = 0, board2Status = 0;
                
                if (Serial_ReadStatus(hSerial, &board1Status, &board2Status)) {
                    std::cout << "Board 1 status: 0x" << std::hex << std::uppercase 
                              << std::setw(2) << std::setfill('0') << static_cast<int>(board1Status) 
                              << " (Binary: ";
                    printBinary(board1Status);
                    std::cout << ")" << std::endl;
                    
                    std::cout << "Board 2 status: 0x" << std::hex << std::uppercase 
                              << std::setw(2) << std::setfill('0') << static_cast<int>(board2Status) 
                              << " (Binary: ";
                    printBinary(board2Status);
                    std::cout << ")" << std::dec << std::endl;
                } else {
                    std::cerr << "Failed to read status!" << std::endl;
                }
                break;
            }

            case 2: {
                std::cout << "\nEnter LED mask for Board 1 (0-255): ";
                int mask;
                std::cin >> mask;
                
                if (mask >= 0 && mask <= 255) {
                    if (Serial_WriteBinaryCommand(hSerial, static_cast<uint8_t>(mask), 0)) {
                        std::cout << "Command sent successfully!" << std::endl;
                    } else {
                        std::cerr << "Failed to send command!" << std::endl;
                    }
                } else {
                    std::cerr << "Invalid mask value!" << std::endl;
                }
                break;
            }

            case 3: {
                std::cout << "\nEnter LED mask for Board 2 (0-255): ";
                int mask;
                std::cin >> mask;
                
                if (mask >= 0 && mask <= 255) {
                    if (Serial_WriteBinaryCommand(hSerial, 0, static_cast<uint8_t>(mask))) {
                        std::cout << "Command sent successfully!" << std::endl;
                    } else {
                        std::cerr << "Failed to send command!" << std::endl;
                    }
                } else {
                    std::cerr << "Invalid mask value!" << std::endl;
                }
                break;
            }

            case 4: {
                std::cout << "\nEnter 6 bytes in hex (e.g., 31 3F 30 30 30 30): ";
                std::string hexInput;
                std::getline(std::cin, hexInput);
                
                uint8_t packet[6];
                int values[6];
                
                if (sscanf(hexInput.c_str(), "%x %x %x %x %x %x", 
                           &values[0], &values[1], &values[2], 
                           &values[3], &values[4], &values[5]) == 6) {
                    
                    for (int i = 0; i < 6; i++) {
                        packet[i] = static_cast<uint8_t>(values[i]);
                    }
                    
                    std::cout << "Sending: ";
                    printHex(packet, 6);
                    
                    if (Serial_SendPacket(hSerial, packet, 6)) {
                        std::cout << "Packet sent!" << std::endl;
                        
                        // Try to read response
                        std::this_thread::sleep_for(std::chrono::milliseconds(100));
                        uint8_t response[256];
                        int bytesRead = Serial_Read(hSerial, response, sizeof(response));
                        
                        if (bytesRead > 0) {
                            std::cout << "Response (" << bytesRead << " bytes): ";
                            printHex(response, bytesRead);
                        }
                    } else {
                        std::cerr << "Failed to send packet!" << std::endl;
                    }
                } else {
                    std::cerr << "Invalid hex input format!" << std::endl;
                }
                break;
            }

            case 5:
                running = false;
                break;

            default:
                std::cerr << "Invalid choice!" << std::endl;
        }
    }

    // Cleanup
    Serial_Close(hSerial);
    Serial_Destroy(hSerial);
    
    std::cout << "\nTest completed." << std::endl;
    return 0;
}