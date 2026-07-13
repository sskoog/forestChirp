#ifndef LOGGER_H
#define LOGGER_H

#include <Arduino.h>

class RingBufferLogger : public Stream {
public:
    static const size_t BUFFER_SIZE = 8192; // 8KB buffer size
    char buffer[BUFFER_SIZE];
    volatile size_t head = 0;
    volatile size_t tail = 0;
    volatile bool overflowed = false;

    size_t write(uint8_t c) override {
        size_t nextHead = (head + 1) % BUFFER_SIZE;
        if (nextHead == tail) {
            // Buffer is full! Overwrite the oldest character.
            tail = (tail + 1) % BUFFER_SIZE;
        }
        buffer[head] = c;
        head = nextHead;
        return 1;
    }

    size_t getFreeSpace() const {
        size_t used = (head >= tail) ? (head - tail) : (BUFFER_SIZE - (tail - head));
        return BUFFER_SIZE - used - 1;
    }

    size_t write(const uint8_t *buffer_in, size_t size) override {
        if (size == 0) return 0;
        
        if (size > getFreeSpace()) {
            if (!overflowed) {
                overflowed = true;
                const char* ovf = "\n[OVF]\n";
                for (int i = 0; i < 7; i++) {
                    write((uint8_t)ovf[i]);
                }
            }
        }
        
        size_t n = 0;
        for (size_t i = 0; i < size; i++) {
            n += write(buffer_in[i]);
        }
        return n;
    }

    void begin(unsigned long baud) {
        #undef Serial
        ::Serial.begin(baud);
        #define Serial myCustomLogger
    }

    int available() override {
        #undef Serial
        int avail = ::Serial.available();
        #define Serial myCustomLogger
        return avail;
    }

    int read() override {
        #undef Serial
        int val = ::Serial.read();
        #define Serial myCustomLogger
        return val;
    }

    int peek() override {
        #undef Serial
        int val = ::Serial.peek();
        #define Serial myCustomLogger
        return val;
    }

    void flush() {
        process();
        #undef Serial
        ::Serial.flush();
        #define Serial myCustomLogger
    }

    operator bool() {
        #undef Serial
        bool val = (bool)::Serial;
        #define Serial myCustomLogger
        return val;
    }

    void process() {
        #undef Serial
        bool connected = (bool)::Serial;
        #define Serial myCustomLogger
        
        if (!connected) {
            return;
        }

        #undef Serial
        // Drain the buffer to the real Serial port
        while (tail != head) {
            ::Serial.write(buffer[tail]);
            tail = (tail + 1) % BUFFER_SIZE;
        }
        
        // Reset overflow flag when fully drained
        overflowed = false;
        #define Serial myCustomLogger
    }
};

extern RingBufferLogger myCustomLogger;

#endif // LOGGER_H
