#ifndef UART_READER_H
#define UART_READER_H

// Переключение между режимами отображения декодирования
// Вариант D: Компактный информативный (0x40→CRC✓)
// Вариант E: С декодированными значениями (TEMP→23.5°C)
// #define HAIER_DECODE_MODE_D  // Закомментируйте для режима E
#define HAIER_DECODE_MODE_E

#include <string>
#include <vector>
#include <thread>
#include <mutex>
#include <sstream>
#include <iomanip>

// Структуры для Haier протокола
struct HaierFrame {
    uint8_t frame_type;
    uint8_t flags;
    uint8_t length;
    std::vector<uint8_t> data;
    uint8_t checksum;
    bool crc_valid;
    bool checksum_valid;
    
    HaierFrame() : frame_type(0), flags(0), length(0), checksum(0), 
                   crc_valid(false), checksum_valid(false) {}
};

// Функции для декодирования Haier протокола
std::string getFrameTypeName(uint8_t type);
std::string getFlagsDescription(uint8_t flags);
std::string decodeHaierData(const std::vector<uint8_t>& data, uint8_t frame_type);
std::string formatHaierFrame(const HaierFrame& frame, const std::vector<uint8_t>& raw_data);
HaierFrame parseHaierFrame(const std::vector<uint8_t>& frame_data);

class UARTReader {
private:
    int uart_fd;
    std::string device_path;
    int baud_rate;
    bool is_open;
    
    // Для работы с фреймами
    std::vector<uint8_t> frame_marker;
    std::vector<uint8_t> buffer;
    
    // Для многопоточности
    mutable std::mutex data_mutex;
    
public:
    // Конструктор
    UARTReader(const std::string& device = "/dev/ttyUSB0", int baud = 9600);
    
    // Деструктор
    ~UARTReader();
    
    // Открыть UART соединение
    bool open();
    
    // Закрыть UART соединение
    void close();
    
    // Настроить параметры UART
    bool configure();
    
    // Прочитать одну строку из UART
    std::string readLine();
    
    // Прочитать определенное количество байт
    std::vector<uint8_t> readBytes(size_t count);
    
    // Прочитать все доступные данные
    std::string readAvailable();
    
    // Прочитать данные в HEX формате
    std::string readLineHex();
    std::string readAvailableHex();
    std::vector<std::string> readBytesHex(size_t count);
    
    // Прочитать фреймы с разделителем FF FF
    std::vector<std::vector<uint8_t>> readFrames();
    std::string readFrameHex();
    void setFrameMarker(const std::vector<uint8_t>& marker);
    
    // Проверить, открыто ли соединение
    bool isOpen() const { return is_open; }
    
    // Записать данные в UART
    bool write(const std::string& data);
    
    // Записать HEX данные в UART (например, "48656C6C6F" -> "Hello")
    bool writeHex(const std::string& hex_data);
    
    // Установить таймаут чтения
    void setTimeout(int timeout_ms);
    
    // Получить имя устройства
    std::string getDevicePath() const { return device_path; }
};

// Класс для управления несколькими UART портами
class MultiUARTReader {
private:
    std::vector<std::unique_ptr<UARTReader>> readers;
    std::vector<std::thread> reader_threads;
    std::mutex output_mutex;
    volatile bool running;
    
    void readerThread(UARTReader* reader, int port_id);
    
public:
    MultiUARTReader();
    ~MultiUARTReader();
    
    // Добавить UART порт
    bool addPort(const std::string& device, int baud_rate);
    
    // Запустить чтение всех портов
    void startReading();
    
    // Остановить чтение
    void stopReading();
    
    // Проверить, запущено ли чтение
    bool isRunning() const { return running; }
};

#endif // UART_READER_H
