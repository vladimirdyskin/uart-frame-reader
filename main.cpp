#include "uart_reader.h"
#include <iostream>
#include <chrono>
#include <thread>
#include <signal.h>
#include <iomanip>
#include <ctime>

// Глобальная переменная для обработки сигналов
MultiUARTReader* global_multi_reader = nullptr;

void signalHandler(int signum) {
    (void)signum; // Подавляем предупреждение о неиспользуемом параметре
    std::cout << "\nПолучен сигнал прерывания. Завершение программы..." << std::endl;
    if (global_multi_reader) {
        global_multi_reader->stopReading();
    }
}

int main(int argc, char* argv[]) {
    // Устанавливаем обработчик сигналов
    signal(SIGINT, signalHandler);
    signal(SIGTERM, signalHandler);
    
    std::string device1 = "/dev/ttyUSB0";
    std::string device2 = "";
    int baud_rate1 = 9600;
    int baud_rate2 = 9600;
    
    // Разбираем аргументы командной строки
    for (int i = 1; i < argc; i++) {
        if (std::string(argv[i]) == "-d1" && i + 1 < argc) {
            device1 = argv[++i];
        } else if (std::string(argv[i]) == "-d2" && i + 1 < argc) {
            device2 = argv[++i];
        } else if (std::string(argv[i]) == "-b1" && i + 1 < argc) {
            baud_rate1 = std::atoi(argv[++i]);
        } else if (std::string(argv[i]) == "-b2" && i + 1 < argc) {
            baud_rate2 = std::atoi(argv[++i]);
        } else if (std::string(argv[i]) == "-h" || std::string(argv[i]) == "--help") {
            std::cout << "Использование: " << argv[0] << " [-d1 устройство1] [-d2 устройство2] [-b1 скорость1] [-b2 скорость2]" << std::endl;
            std::cout << "  -d1 устройство1  Путь к первому UART устройству (по умолчанию: /dev/ttyUSB0)" << std::endl;
            std::cout << "  -d2 устройство2  Путь ко второму UART устройству (опционально)" << std::endl;
            std::cout << "  -b1 скорость1    Скорость передачи для первого порта (по умолчанию: 9600)" << std::endl;
            std::cout << "  -b2 скорость2    Скорость передачи для второго порта (по умолчанию: 9600)" << std::endl;
            std::cout << "  -h, --help       Показать эту справку" << std::endl;
            std::cout << std::endl;
            std::cout << "Примеры:" << std::endl;
            std::cout << "  " << argv[0] << " -d1 /dev/cu.usbmodem55340001491 -b1 9600" << std::endl;
            std::cout << "  " << argv[0] << " -d1 /dev/ttyUSB0 -d2 /dev/ttyUSB1 -b1 9600 -b2 115200" << std::endl;
            return 0;
        }
    }
    
    std::cout << "=== Multi UART Frame Reader ===" << std::endl;
    std::cout << "Порт 1: " << device1 << " (" << baud_rate1 << " бод)" << std::endl;
    if (!device2.empty()) {
        std::cout << "Порт 2: " << device2 << " (" << baud_rate2 << " бод)" << std::endl;
    }
    std::cout << "Разделитель фреймов: FF FF" << std::endl;
    std::cout << "Для остановки нажмите Ctrl+C" << std::endl;
    std::cout << "===============================" << std::endl;
    
    // Создаем объект для работы с несколькими UART портами
    MultiUARTReader multi_reader;
    global_multi_reader = &multi_reader;
    
    // Добавляем первый порт
    if (!multi_reader.addPort(device1, baud_rate1)) {
        std::cerr << "Не удалось открыть первый UART порт: " << device1 << std::endl;
        std::cerr << "Проверьте:" << std::endl;
        std::cerr << "1. Правильность пути к устройству" << std::endl;
        std::cerr << "2. Права доступа к устройству" << std::endl;
        std::cerr << "3. Подключено ли устройство" << std::endl;
        return 1;
    }
    
    // Добавляем второй порт если указан
    if (!device2.empty()) {
        if (!multi_reader.addPort(device2, baud_rate2)) {
            std::cerr << "Предупреждение: Не удалось открыть второй UART порт: " << device2 << std::endl;
            std::cerr << "Продолжаем работу только с первым портом" << std::endl;
        }
    }
    
    // Запускаем чтение
    multi_reader.startReading();
    
    // Основной цикл - ждем сигнала завершения
    while (multi_reader.isRunning()) {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
    
    global_multi_reader = nullptr;
    return 0;
}
