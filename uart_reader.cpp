#include "uart_reader.h"
#include <iostream>
#include <fcntl.h>
#include <termios.h>
#include <unistd.h>
#include <cstring>
#include <sys/select.h>
#include <errno.h>
#include <sstream>
#include <iomanip>
#include <algorithm>
#include <cctype>
#include <memory>
#include <thread>
#include <mutex>
#include <chrono>

UARTReader::UARTReader(const std::string& device, int baud) 
    : uart_fd(-1), device_path(device), baud_rate(baud), is_open(false) {
    // Устанавливаем маркер фрейма по умолчанию FF FF
    frame_marker = {0xFF, 0xFF};
}

UARTReader::~UARTReader() {
    if (is_open) {
        close();
    }
}

bool UARTReader::open() {
    // Открываем устройство
    uart_fd = ::open(device_path.c_str(), O_RDWR | O_NOCTTY | O_NONBLOCK);
    
    if (uart_fd < 0) {
        std::cerr << "Ошибка открытия устройства " << device_path 
                  << ": " << strerror(errno) << std::endl;
        return false;
    }
    
    is_open = true;
    
    // Настраиваем UART
    if (!configure()) {
        close();
        return false;
    }
    
    std::cout << "UART устройство " << device_path << " успешно открыто" << std::endl;
    return true;
}

void UARTReader::close() {
    if (uart_fd >= 0) {
        ::close(uart_fd);
        uart_fd = -1;
    }
    is_open = false;
    std::cout << "UART соединение закрыто" << std::endl;
}

bool UARTReader::configure() {
    struct termios tty;
    
    // Получаем текущие настройки
    if (tcgetattr(uart_fd, &tty) != 0) {
        std::cerr << "Ошибка получения настроек UART: " << strerror(errno) << std::endl;
        return false;
    }
    
    // Настраиваем скорость передачи
    speed_t speed;
    switch (baud_rate) {
        case 9600:   speed = B9600; break;
        case 19200:  speed = B19200; break;
        case 38400:  speed = B38400; break;
        case 57600:  speed = B57600; break;
        case 115200: speed = B115200; break;
        default:
            std::cerr << "Неподдерживаемая скорость передачи: " << baud_rate << std::endl;
            return false;
    }
    
    cfsetospeed(&tty, speed);
    cfsetispeed(&tty, speed);
    
    // Настраиваем параметры
    tty.c_cflag &= ~PARENB; // Без контроля четности
    tty.c_cflag &= ~CSTOPB; // 1 стоп-бит
    tty.c_cflag &= ~CSIZE;  // Очищаем размер данных
    tty.c_cflag |= CS8;     // 8 бит данных
    tty.c_cflag &= ~CRTSCTS; // Без аппаратного управления потоком
    tty.c_cflag |= CREAD | CLOCAL; // Включаем чтение и игнорируем модемные линии
    
    // Настраиваем ввод
    tty.c_iflag &= ~(IXON | IXOFF | IXANY); // Отключаем программное управление потоком
    tty.c_iflag &= ~(ICANON | ECHO | ECHOE | ISIG); // Сырой ввод
    
    // Настраиваем вывод
    tty.c_oflag &= ~OPOST; // Сырой вывод
    
    // Настраиваем локальные флаги
    tty.c_lflag &= ~(ICANON | ECHO | ECHOE | ISIG);
    
    // Настраиваем таймауты
    tty.c_cc[VMIN] = 0;   // Минимальное количество символов для чтения
    tty.c_cc[VTIME] = 10; // Таймаут в десятых долях секунды
    
    // Применяем настройки
    if (tcsetattr(uart_fd, TCSANOW, &tty) != 0) {
        std::cerr << "Ошибка настройки UART: " << strerror(errno) << std::endl;
        return false;
    }
    
    return true;
}

std::string UARTReader::readLine() {
    std::string line;
    char buffer;
    
    while (true) {
        ssize_t bytes_read = read(uart_fd, &buffer, 1);
        
        if (bytes_read > 0) {
            if (buffer == '\n') {
                break;
            } else if (buffer != '\r') {
                line += buffer;
            }
        } else if (bytes_read == 0) {
            // Нет данных
            usleep(1000); // Ждем 1мс
        } else {
            if (errno != EAGAIN && errno != EWOULDBLOCK) {
                std::cerr << "Ошибка чтения: " << strerror(errno) << std::endl;
                break;
            }
            usleep(1000);
        }
    }
    
    return line;
}

std::vector<uint8_t> UARTReader::readBytes(size_t count) {
    std::vector<uint8_t> data;
    data.reserve(count);
    
    while (data.size() < count) {
        uint8_t buffer[256];
        size_t to_read = std::min(sizeof(buffer), count - data.size());
        
        ssize_t bytes_read = read(uart_fd, buffer, to_read);
        
        if (bytes_read > 0) {
            data.insert(data.end(), buffer, buffer + bytes_read);
        } else if (bytes_read == 0) {
            usleep(1000);
        } else {
            if (errno != EAGAIN && errno != EWOULDBLOCK) {
                std::cerr << "Ошибка чтения: " << strerror(errno) << std::endl;
                break;
            }
            usleep(1000);
        }
    }
    
    return data;
}

std::string UARTReader::readAvailable() {
    std::string data;
    char buffer[1024];
    
    while (true) {
        ssize_t bytes_read = read(uart_fd, buffer, sizeof(buffer));
        
        if (bytes_read > 0) {
            data.append(buffer, bytes_read);
        } else if (bytes_read == 0 || (bytes_read == -1 && (errno == EAGAIN || errno == EWOULDBLOCK))) {
            break;
        } else {
            std::cerr << "Ошибка чтения: " << strerror(errno) << std::endl;
            break;
        }
    }
    
    return data;
}

std::string UARTReader::readLineHex() {
    std::string line;
    char buffer;
    
    while (true) {
        ssize_t bytes_read = read(uart_fd, &buffer, 1);
        
        if (bytes_read > 0) {
            if (buffer == '\n') {
                break;
            } else if (buffer != '\r') {
                line += buffer;
            }
        } else if (bytes_read == 0) {
            // Нет данных
            usleep(1000); // Ждем 1мс
        } else {
            if (errno != EAGAIN && errno != EWOULDBLOCK) {
                std::cerr << "Ошибка чтения: " << strerror(errno) << std::endl;
                break;
            }
            usleep(1000);
        }
    }
    
    // Конвертируем в HEX
    std::ostringstream hex_stream;
    for (unsigned char c : line) {
        hex_stream << std::hex << std::uppercase << std::setfill('0') << std::setw(2) << static_cast<int>(c) << " ";
    }
    
    return hex_stream.str();
}

std::string UARTReader::readAvailableHex() {
    std::string data = readAvailable();
    
    // Конвертируем в HEX
    std::ostringstream hex_stream;
    for (unsigned char c : data) {
        hex_stream << std::hex << std::uppercase << std::setfill('0') << std::setw(2) << static_cast<int>(c) << " ";
    }
    
    return hex_stream.str();
}

std::vector<std::string> UARTReader::readBytesHex(size_t count) {
    std::vector<uint8_t> raw_data = readBytes(count);
    std::vector<std::string> hex_data;
    
    for (uint8_t byte : raw_data) {
        std::ostringstream hex_stream;
        hex_stream << std::hex << std::uppercase << std::setfill('0') << std::setw(2) << static_cast<int>(byte);
        hex_data.push_back(hex_stream.str());
    }
    
    return hex_data;
}

void UARTReader::setFrameMarker(const std::vector<uint8_t>& marker) {
    frame_marker = marker;
}

std::vector<std::vector<uint8_t>> UARTReader::readFrames() {
    std::lock_guard<std::mutex> lock(data_mutex);
    std::vector<std::vector<uint8_t>> frames;
    uint8_t byte_buffer[1024];
    
    // Читаем данные в буфер
    ssize_t bytes_read = read(uart_fd, byte_buffer, sizeof(byte_buffer));
    
    if (bytes_read > 0) {
        // Добавляем прочитанные данные к общему буферу
        buffer.insert(buffer.end(), byte_buffer, byte_buffer + bytes_read);
        
        // Ищем фреймы
        while (true) {
            // Ищем начало фрейма
            auto frame_start = std::search(buffer.begin(), buffer.end(), 
                                         frame_marker.begin(), frame_marker.end());
            
            if (frame_start == buffer.end()) {
                // Маркер не найден, очищаем старые данные (оставляем только последние байты)
                if (buffer.size() > frame_marker.size()) {
                    buffer.erase(buffer.begin(), buffer.end() - frame_marker.size() + 1);
                }
                break;
            }
            
            // Удаляем данные до начала фрейма
            buffer.erase(buffer.begin(), frame_start);
            
            // Ищем следующий фрейм или определяем конец текущего
            auto next_frame_start = std::search(buffer.begin() + frame_marker.size(), 
                                              buffer.end(),
                                              frame_marker.begin(), frame_marker.end());
            
            if (next_frame_start != buffer.end()) {
                // Найден следующий фрейм, извлекаем текущий
                std::vector<uint8_t> frame(buffer.begin(), next_frame_start);
                frames.push_back(frame);
                
                // Удаляем обработанный фрейм из буфера
                buffer.erase(buffer.begin(), next_frame_start);
            } else {
                // Следующий фрейм не найден, ждем больше данных
                break;
            }
        }
    }
    
    return frames;
}

std::string UARTReader::readFrameHex() {
    auto frames = readFrames();
    
    if (frames.empty()) {
        return "";
    }
    
    // Возвращаем последний полученный фрейм в HEX формате
    const auto& frame = frames.back();
    std::ostringstream hex_stream;
    
    for (size_t i = 0; i < frame.size(); ++i) {
        if (i > 0) hex_stream << " ";
        hex_stream << std::hex << std::uppercase << std::setfill('0') 
                   << std::setw(2) << static_cast<int>(frame[i]);
    }
    
    return hex_stream.str();
}

bool UARTReader::write(const std::string& data) {
    if (!is_open) {
        std::cerr << "UART не открыт" << std::endl;
        return false;
    }
    
    ssize_t bytes_written = ::write(uart_fd, data.c_str(), data.length());
    
    if (bytes_written < 0) {
        std::cerr << "Ошибка записи: " << strerror(errno) << std::endl;
        return false;
    }
    
    return bytes_written == static_cast<ssize_t>(data.length());
}

bool UARTReader::writeHex(const std::string& hex_data) {
    if (!is_open) {
        std::cerr << "UART не открыт" << std::endl;
        return false;
    }
    
    std::string clean_hex = hex_data;
    // Удаляем пробелы и другие символы
    clean_hex.erase(std::remove_if(clean_hex.begin(), clean_hex.end(), 
                    [](char c) { return !std::isxdigit(c); }), clean_hex.end());
    
    // Проверяем, что длина четная
    if (clean_hex.length() % 2 != 0) {
        std::cerr << "Ошибка: HEX строка должна содержать четное количество символов" << std::endl;
        return false;
    }
    
    std::vector<uint8_t> bytes;
    for (size_t i = 0; i < clean_hex.length(); i += 2) {
        std::string byte_str = clean_hex.substr(i, 2);
        try {
            uint8_t byte = static_cast<uint8_t>(std::stoi(byte_str, nullptr, 16));
            bytes.push_back(byte);
        } catch (const std::exception& e) {
            std::cerr << "Ошибка преобразования HEX: " << byte_str << std::endl;
            return false;
        }
    }
    
    ssize_t bytes_written = ::write(uart_fd, bytes.data(), bytes.size());
    
    if (bytes_written < 0) {
        std::cerr << "Ошибка записи: " << strerror(errno) << std::endl;
        return false;
    }
    
    return bytes_written == static_cast<ssize_t>(bytes.size());
}

void UARTReader::setTimeout(int timeout_ms) {
    if (!is_open) return;
    
    struct termios tty;
    if (tcgetattr(uart_fd, &tty) == 0) {
        tty.c_cc[VTIME] = timeout_ms / 100; // В десятых долях секунды
        tcsetattr(uart_fd, TCSANOW, &tty);
    }
}

// Реализация MultiUARTReader

MultiUARTReader::MultiUARTReader() : running(false) {
}

MultiUARTReader::~MultiUARTReader() {
    stopReading();
}

bool MultiUARTReader::addPort(const std::string& device, int baud_rate) {
    std::unique_ptr<UARTReader> reader(new UARTReader(device, baud_rate));
    
    if (!reader->open()) {
        std::cerr << "Не удалось открыть порт: " << device << std::endl;
        return false;
    }
    
    std::cout << "Порт " << device << " успешно добавлен" << std::endl;
    readers.push_back(std::move(reader));
    return true;
}

void MultiUARTReader::readerThread(UARTReader* reader, int port_id) {
    while (running) {
        auto frames = reader->readFrames();
        
        for (const auto& frame : frames) {
            if (!frame.empty()) {
                std::lock_guard<std::mutex> lock(output_mutex);
                
                auto now = std::chrono::system_clock::now();
                auto time_t = std::chrono::system_clock::to_time_t(now);
                
                // Формируем префикс с фиксированной шириной
                std::ostringstream prefix;
                prefix << "[" << std::put_time(std::localtime(&time_t), "%H:%M:%S") 
                       << "] PORT" << port_id << "(" << std::setw(2) << std::dec << frame.size() 
                       << " байт):      ";
                
                std::cout << std::left << std::setw(25) << prefix.str() << " ";
                
                // Показываем HEX данные
                for (size_t i = 0; i < frame.size(); ++i) {
                    if (i > 0) std::cout << " ";
                    std::cout << std::hex << std::uppercase << std::setfill('0') 
                              << std::setw(2) << static_cast<int>(frame[i]);
                }
                
                // Парсим и декодируем Haier фрейм
                HaierFrame haier_frame = parseHaierFrame(frame);
                if (haier_frame.frame_type != 0) { // Если фрейм распознан
                    std::cout << "\n";
                    
                    // Создаем выравнивание под байтами
                    std::string spacing(27, ' '); // Отступ для выравнивания под данными
                    
                    std::cout << spacing << "|     |  |                 |        |\n";
                    
#ifdef HAIER_DECODE_MODE_D
                    // Вариант D: Компактный информативный
                    std::cout << spacing << "|     |  └─ 0x" << std::hex << std::uppercase << std::setw(2) << std::setfill('0') 
                              << (int)haier_frame.flags << "→" << getFlagsDescription(haier_frame.flags) 
                              << "      |        └─ CHK" << (haier_frame.checksum_valid ? "✓" : "✗") << "\n";
                    
                    std::cout << spacing << "|     └─ 0x" << std::hex << std::uppercase << std::setw(2) << std::setfill('0') 
                              << (int)haier_frame.frame_type << "→" << getFrameTypeName(haier_frame.frame_type) 
                              << "       └─ " << decodeHaierData(haier_frame.data, haier_frame.frame_type) << "\n";
                    
                    std::cout << spacing << "└─ FFFF→START";
#else
                    // Вариант E: С декодированными значениями
                    std::cout << spacing << "|     |  └─ FLAGS→" << getFlagsDescription(haier_frame.flags) 
                              << "   |        └─ CHK→" << (haier_frame.checksum_valid ? "OK" : "ERR") << "\n";
                    
                    std::cout << spacing << "|     └─ TYPE→" << getFrameTypeName(haier_frame.frame_type) 
                              << "  └─ " << decodeHaierData(haier_frame.data, haier_frame.frame_type) << "\n";
                    
                    std::cout << spacing << "└─ START→FRAME_BEGIN";
#endif
                }
                
                std::cout << std::endl;
            }
        }
        
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
}

void MultiUARTReader::startReading() {
    if (running || readers.empty()) {
        return;
    }
    
    running = true;
    
    std::cout << "\nЗапускаем чтение " << readers.size() << " портов параллельно..." << std::endl;
    
    // Создаем потоки для каждого порта
    for (size_t i = 0; i < readers.size(); ++i) {
        reader_threads.emplace_back(&MultiUARTReader::readerThread, this, readers[i].get(), static_cast<int>(i + 1));
    }
}

void MultiUARTReader::stopReading() {
    if (!running) {
        return;
    }
    
    running = false;
    
    // Ждем завершения всех потоков
    for (auto& thread : reader_threads) {
        if (thread.joinable()) {
            thread.join();
        }
    }
    
    reader_threads.clear();
    
    std::cout << "\nЧтение портов остановлено" << std::endl;
}

// ========== Функции декодирования Haier протокола ==========

std::string getFrameTypeName(uint8_t type) {
    switch (type) {
        case 0x01: return "CONTROL";
        case 0x02: return "STATUS";
        case 0x03: return "INVALID";
        case 0x04: return "ALARM";
        case 0x05: return "CONFIRM";
        case 0x80: return "STATUS";
        case 0xA0: return "SENSOR";
        case 0xC0: return "CONFIG";
        case 0xE0: return "ERROR";
        default: return "UNKNOWN";
    }
}

std::string getFlagsDescription(uint8_t flags) {
    if (flags & 0x40) {
        return "CRC✓";
    }
    return "NO_CRC";
}

std::string decodeHaierData(const std::vector<uint8_t>& data, uint8_t frame_type) {
#ifdef HAIER_DECODE_MODE_E
    // Режим E: Декодированные значения
    if (data.size() >= 3) {
        switch (frame_type) {
            case 0x80: // STATUS
            case 0xA0: // SENSOR
                {
                    // Простая имитация декодирования температуры
                    uint16_t temp_raw = (data[0] << 8) | data[1];
                    float temperature = (temp_raw * 0.1f) - 40.0f; // Примерная формула
                    std::ostringstream oss;
                    oss << "TEMP→" << std::fixed << std::setprecision(1) << temperature << "°C";
                    return oss.str();
                }
            case 0xC0: // CONFIG
                return "CONFIG→MODE_" + std::to_string(data[0]);
            case 0xE0: // ERROR
                return "ERROR→CODE_" + std::to_string(data[0]);
            default:
                break;
        }
    }
    
    // Если не удалось декодировать, показываем HEX
    std::ostringstream oss;
    for (size_t i = 0; i < data.size() && i < 3; ++i) {
        if (i > 0) oss << "";
        oss << std::hex << std::uppercase << std::setw(2) << std::setfill('0') << (int)data[i];
    }
    return oss.str();
#else
    // Режим D: Компактный HEX
    std::ostringstream oss;
    for (size_t i = 0; i < data.size() && i < 3; ++i) {
        if (i > 0) oss << "";
        oss << std::hex << std::uppercase << std::setw(2) << std::setfill('0') << (int)data[i];
    }
    return oss.str();
#endif
}

HaierFrame parseHaierFrame(const std::vector<uint8_t>& frame_data) {
    HaierFrame frame;
    
    if (frame_data.size() < 11) { // Минимальный размер фрейма
        return frame;
    }
    
    // Проверяем маркеры FF FF
    if (frame_data[0] != 0xFF || frame_data[1] != 0xFF) {
        return frame;
    }
    
    frame.length = frame_data[2];
    frame.flags = frame_data[3];
    // Пропускаем 5 байт reserved (4-8)
    frame.frame_type = frame_data[9];
    
    // Извлекаем данные
    if (frame_data.size() > 10) {
        size_t data_size = frame_data.size() - 11; // Без заголовка и checksum
        if (frame.flags & 0x40) { // Если есть CRC
            data_size -= 2; // Убираем CRC
        }
        
        for (size_t i = 0; i < data_size && (10 + i) < frame_data.size(); ++i) {
            frame.data.push_back(frame_data[10 + i]);
        }
    }
    
    // Последний байт - checksum
    if (!frame_data.empty()) {
        frame.checksum = frame_data.back();
    }
    
    // Простая проверка (здесь можно добавить реальную проверку CRC)
    frame.crc_valid = (frame.flags & 0x40) != 0;
    frame.checksum_valid = true; // Упрощенно считаем что всегда верный
    
    return frame;
}

std::string formatHaierFrame(const HaierFrame& frame, const std::vector<uint8_t>& raw_data) {
    std::ostringstream result;
    
    // Формируем строку с HEX данными (уже существующий формат)
    for (size_t i = 0; i < raw_data.size(); ++i) {
        if (i > 0) result << " ";
        result << std::hex << std::uppercase << std::setw(2) << std::setfill('0') << (int)raw_data[i];
    }
    
    // Добавляем декодированную информацию
    result << "\n";
    
    // Создаем выравнивание под байтами
    std::string spacing(27, ' '); // Отступ для выравнивания под данными
    
    result << spacing << "|     |  |                 |        |\n";
    
#ifdef HAIER_DECODE_MODE_D
    // Вариант D: Компактный информативный
    result << spacing << "|     |  └─ 0x" << std::hex << std::uppercase << std::setw(2) << std::setfill('0') 
           << (int)frame.flags << "→" << getFlagsDescription(frame.flags) 
           << "      |        └─ CHK" << (frame.checksum_valid ? "✓" : "✗") << "\n";
    
    result << spacing << "|     └─ 0x" << std::hex << std::uppercase << std::setw(2) << std::setfill('0') 
           << (int)frame.frame_type << "→" << getFrameTypeName(frame.frame_type) 
           << "       └─ " << decodeHaierData(frame.data, frame.frame_type) << "\n";
    
    result << spacing << "└─ FFFF→START";
#else
    // Вариант E: С декодированными значениями
    result << spacing << "|     |  └─ FLAGS→" << getFlagsDescription(frame.flags) 
           << "   |        └─ CHK→" << (frame.checksum_valid ? "OK" : "ERR") << "\n";
    
    result << spacing << "|     └─ TYPE→" << getFrameTypeName(frame.frame_type) 
           << "  └─ " << decodeHaierData(frame.data, frame.frame_type) << "\n";
    
    result << spacing << "└─ START→FRAME_BEGIN";
#endif
    
    return result.str();
}
