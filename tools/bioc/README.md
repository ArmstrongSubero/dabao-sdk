# bioc

Builds a program for a BIO core of the Baochip 1x from C or from assembly, and gives it back as a C header for the Dabao SDK, a Python file for the baobio module of the CircuitPython port, and a listing. A C program can also hand its own functions to the cores with one call, and a CircuitPython program can do the same with functions written in Python.

Armstrong Subero, Apache License 2.0

## Why

A BIO core is a small RISC V processor whose upper sixteen registers are its FIFOs, its pins, its events and its clock. That makes it easy to drive from assembly and awkward from anything else, for two reasons.

The first is that a C compiler has no idea those registers exist. The second is that the core looks at two bit fields of every instruction as if they named registers, even when the instruction keeps part of a number there. An instruction that adds 20, shifts by 20 or loads the constant 0x80000 will stop the core until its next quantum or pull a word out of a FIFO, although nothing in the source asked for that.

bioc deals with both. The header biocore.h gives C the registers as plain calls, and bioc.py reads the compiler's output, finds every instruction the core would misread and rewrites it into ones that do the same work.

## A function on a core

Write an ordinary program for the main CPU, and hand any function in it to a BIO core with bio_run. The function then runs on that core by itself, with the main CPU free for other work. This is a serial port, the sender on core 0 and the receiver on core 1.

```c
#include "bao.h"
#include "biorun.h"

#define UART_PIN  2
#define BAUD      115200u

void uart_tx(uint32_t pin);
void uart_rx(uint32_t pin, uint32_t bit);

static void got(uint32_t value)
{
    mini_printf("%c", (char)value);
}

int main(void)
{
    bao_init();

    bio_on_result(1, got);
    bio_run_every(uart_tx, 0, BAUD, UART_PIN);
    bio_run(uart_rx, 1, UART_PIN, FCLK_HZ / BAUD);

    bio_put(0, 'A');

    while (1) {
    }
}

void uart_tx(uint32_t pin)
{
    drive(pin, 1);

    while (1) {
        uint32_t frame = ((get() & 0xFFu) << 1) | 0x200u;
        uint32_t i;

        for (i = 0; i < 10u; i++) {
            tick();
            drive(pin, frame & 1u);
            frame >>= 1;
        }
    }
}

void uart_rx(uint32_t pin, uint32_t bit)
{
    while (1) {
        uint32_t value = 0;
        uint32_t start;
        uint32_t i;

        wait_fall(pin);
        start = mark();

        for (i = 0; i < 8u; i++) {
            until(start, bit + bit / 2u + i * bit);
            value |= sample(pin) << i;
        }

        until(start, 9u * bit + bit / 2u);

        if (sample(pin)) {
            put(value);
        }
    }
}
```

```
python bioc.py main.c
bao_flash run COM5 serial
```

bioc finds every function named in a bio_run or bio_run_every call, builds it for that core together with whatever it calls in the same file, and writes them all to bio_cores.h beside main.c. It also puts biorun.h and biocore.h there. Run it again whenever one of those functions changes.

## The words a protocol is written in

These are the calls inside a core function. Pins are 0 to 15 for PB0 to PB15 and 16 to 31 for PC0 to PC15. Times are counted in clocks of the core's own 700 MHz clock, and BIO_US(n) and BIO_MS(n) turn microseconds and milliseconds into clocks.

| Call | What it does |
|---|---|
| tick() | Waits for the next beat of the rate the core was started with |
| drive(pin, level) | Makes the pin an output at that level |
| release(pin) | Lets the pin go, so a pull up or the other side sets it |
| sample(pin) | The level of the pin, 0 or 1 |
| wait_high(pin), wait_low(pin) | Waits for a level |
| wait_rise(pin), wait_fall(pin) | Waits for an edge |
| mark() | The clock count now |
| since(start) | Clocks gone by since a mark |
| until(start, clocks) | Waits until that many clocks after a mark |
| wait_clocks(clocks) | Waits that many clocks from now |
| pulse(pin, clocks) | Drives the pin high for that long, then low |
| width(pin, level) | Waits for the pin to reach the level and gives how long it stayed there |
| get() | The next word the main CPU sent to this core, waiting for one |
| put(value) | A word back to the main CPU |

The Propeller words high, low, toggle, input, pause and pause_us are there as well, along with send and receive for a FIFO named by number, and notify and wait_for for the event bits.

## Starting a core

| Call on the main CPU | What it does |
|---|---|
| bio_run(function, core, arguments) | Starts the function on that core at full speed |
| bio_run_every(function, core, hz, arguments) | The same, with tick() beating at hz |
| bio_stop(core) | Stops one core |
| bio_pins(mask) | Hands pins to the BIO that bioc could not see in the source |

Up to seven arguments follow the core number, each one a 32 bit word, and they arrive as the parameters of the function. The core number has to be written as 0, 1, 2 or 3, since bioc builds the function for that core.

The slowest rate bio_run_every can give is about 10700 Hz, because the divider behind it has 16 bits. Anything slower is timed with mark and until, as the servo example does for its 20 ms frame.

A pin a function uses is handed to the BIO for you when it is a number in the source or an argument that ends up in drive, sample or one of the other pin calls. A pin worked out some other way needs bio_pins in main.

Starting another core starts the running ones again from the top, so that all of them begin in step. That is how the chip starts cores, and it means the bio_run calls belong together at the start of main.

## Words to and from a core

| Call on the main CPU | What it does |
|---|---|
| bio_put(core, value) | A word for the core's get(), waiting for room |
| bio_get(core) | The next word from the core's put(), waiting for one |
| bio_has(core) | Whether a word is waiting |
| bio_on_result(core, handler) | Calls handler(value) from an interrupt for every word the core puts |

A core takes its arguments and the words for get() on the FIFO with its own number, and there are four FIFOs for all the cores together. A function that calls put answers on the FIFO two further on, so core 0 answers on FIFO 2 and core 1 on FIFO 3, as long as no running core listens there. When one does, as with cores 0 and 2 or cores 1 and 3 started together, bioc gives the function a free FIFO in its place and bio_get, bio_has and bio_on_result follow it, so nothing changes in the program. With three cores listening there is one FIFO left to answer on, and with four there is none. bioc stops the build and says so, and the answers then belong in a shared variable. A program from the bio folder and a CircuitPython core function keep the fixed FIFOs. Each FIFO holds eight words. A core that puts a ninth word before the main CPU has taken one waits there until there is room.

bio_on_result takes over interrupt array 10 of the Baochip, which the GPIO, USB and SD card interrupts also use. A program that needs those interrupts should poll with bio_has in place of it.

## Shared variables

A variable declared with BIO_SHARED at the top of main.c is one variable for the main CPU and for every core function, with nothing to send.

```c
BIO_SHARED(uint32_t, servo_us);

int main(void)
{
    bao_init();

    servo_us = 1500;
    bio_run(servo, 0, 2);

    delay_ms(1000);
    servo_us = 1000;

    while (1) {
    }
}

void servo(uint32_t pin)
{
    uint32_t frame = mark();

    while (1) {
        pulse(pin, BIO_US(servo_us));

        until(frame, BIO_MS(20));
        frame += BIO_MS(20);
    }
}
```

The shared variables live together in one page of main CPU memory, and that page is the only memory outside themselves the cores are let into. Nothing locks them, so keep a shared variable to one word that one side writes.

## Assembly with the same call

A name in bio_run that is not a function in main.c is looked for in the bio folder beside it, first as name.s and then as name.c. This starts an assembly square wave on core 0 beside a C function on core 1.

```c
bio_pins(1u << 2);
bio_run_every(strobe, 0, 400000u, 1u << 2);
bio_run(count_edges, 1, 2, BIO_MS(1));
```

The assembly program reads its arguments from its own FIFO in the order they were given, and bio_pins hands it the pin, since bioc does not read pin use out of assembly. If main.c has shared variables, the first word every core receives is the address of their page, ahead of the arguments.

## The same from CircuitPython

In CircuitPython the functions for the cores are written in Python, in code.py beside the rest of the program, and started with one call. This is the serial port again, and code.py is the only source file.

```python
import time
import biorun

UART_PIN = 2
BAUD = 115200


def uart_tx(pin):
    drive(pin, 1)

    while True:
        frame = ((get() & 0xFF) << 1) | 0x200

        for i in range(10):
            tick()
            drive(pin, frame & 1)
            frame >>= 1


def uart_rx(pin, bit):
    while True:
        value = 0

        wait_fall(pin)
        start = mark()

        for i in range(8):
            until(start, bit + bit // 2 + i * bit)
            value |= sample(pin) << i

        until(start, 9 * bit + bit // 2)

        if sample(pin):
            put(value)


biorun.run_every(uart_tx, 0, BAUD, UART_PIN)
biorun.run(uart_rx, 1, UART_PIN, biorun.FCLK_HZ // BAUD)
time.sleep(0.01)

biorun.put(0, ord("A"))
print(chr(biorun.get(1)))
```

```
python bioc.py code.py
```

bioc finds every function named in a biorun.run or biorun.run_every call, turns it and whatever it calls into machine code for that core, and writes them all to biocores.py beside code.py, along with biorun.py. Copy code.py, biocores.py and biorun.py to the CIRCUITPY drive. Run bioc again whenever one of those functions changes. On the board the main program runs as ordinary CircuitPython, and the core functions sit in it unused, since the cores run the built copies.

| Call in the main program | What it does |
|---|---|
| biorun.run(function, core, arguments) | Starts the function on that core at full speed |
| biorun.run_every(function, core, hz, arguments) | The same, with tick() beating at hz |
| biorun.stop(core), biorun.stop_all() | Stops one core, or all of them and gives the pins back |
| biorun.pins(mask) | Hands pins to the BIO that bioc could not see in the source, called before run |
| biorun.put(core, value) | A word for the core's get(), waiting for room |
| biorun.get(core) | The next word from the core's put(), waiting for one |
| biorun.has(core) | Whether a word is waiting |
| biorun.Shared(words) | Memory the main program and the core functions both reach |
| biorun.snap(core) | Lines the pin changes of every core up to the ticks of one core |
| biorun.us(n), biorun.ms(n) | Microseconds and milliseconds as clocks |

The core number is written as 0, 1, 2 or 3, or as a name set to one of those at the top of code.py.

### What a core function can be written with

A core works in whole 32 bit numbers that wrap around, with nothing below zero, so the Python of a core function is the part of Python that fits that.

| Python | In a core function |
|---|---|
| Numbers, and names set to numbers at the top of code.py | Yes, and sums of them are worked out by bioc |
| + - * // % & \| ^ << >> ~ and the comparisons | Yes |
| and, or, not, x if c else y | Yes |
| if, elif, else, while, break, continue, pass, return | Yes |
| for i in range(...) | Yes, with a step that is a number above zero |
| A list of a fixed length, as in regs = [1, 2, 3] or buf = [0] * 8 | Yes, read and written as regs[i], with no check that i is inside |
| Calls to the words above and to other functions of code.py | Yes |
| A tuple of numbers at the top of code.py, read as TABLE[i] | Yes, it becomes a table in the core |
| Shared memory, read and written as name[i] | Yes |
| peek(address), poke(address, value) | A word of shared memory by its address |
| us(n), ms(n) | Clocks for a time |
| Text, floats, /, print, import, classes, lists that grow | No, bioc says which line |

Everything in the two tables of words further up works the same from Python. A core function gives the same numbers as the same lines run as Python with every number held to 32 bits, which tests/fuzz_core.py checks on thousands of random functions.

### Shared memory

```python
shared = biorun.Shared(4)


def servo(pin):
    frame = mark()

    while True:
        pulse(pin, us(shared[0]))

        until(frame, ms(20))
        frame += ms(20)


shared[0] = 1500
biorun.run(servo, 0, 2)
```

biorun.Shared(words) is made at the top of code.py, before the first run. Both sides read and write it as name[i], a 32 bit word each. Each one is a block of whole 4096 byte pages of its own, up to four of them, and a core reaches those blocks and nothing else of the main program's memory. shared.memory is the same block as bytes, for memoryview and slices, and shared.flush() after writing through it makes the cores see it. Nothing locks a shared word, so keep each one to a single side that writes.

It needs a CircuitPython firmware whose baobio module has Memory. On an older firmware everything else here works and biorun.Shared raises an error.

### A VGA picture

The py_vga example makes 640x480 VGA at 60 Hz from three Python functions: one feeds a 320x240 picture out of shared memory, one puts it on the six colour pins and one makes the sync signals. Each core is started with run_every at 12.5 MHz, half the pixel clock, so one tick is one pixel of the picture, and biorun.snap lines the pins of all three up to one core. The main program draws by writing bytes into the shared memory.

### C functions and assembly from code.py

A name in run that is not a function of code.py is looked for in cores.c beside it, as a C function written with the same words, and then in the bio folder as name.s or name.c. Use --cores for a C file with another name. Those are imported from biocores, as in from biocores import spi. The --keep-c option also writes the C that each Python function became, one file for each function and core.

### What differs from C

* There is no on_result. Poll with biorun.has.
* A pin has to be one of the header pins the board module names.
* The display of the baovga module cannot run at the same time, since it takes the cores and the first memory window.
* A pin stays with the BIO after biorun.stop until the next run or stop_all.
* A name used in a core function must not be a word of C, one of the words above, or start with bio.

## Things to know

* A core function runs on the core and nowhere else. Calling it from main does nothing.
* A core has no C library. Initialise a local array one element at a time, since the compiler turns a braced list into a call to memcpy.
* All four cores share one output enable for each pin. Two cores cannot both act as open drain on the same pin, because one core's release lets go of what the other is holding low. The I2C example gives its test device pins of its own for that reason.

## A program on its own

A core program can also be a file of its own, which is the way to share one program between C and CircuitPython.

```c
#include "biocore.h"

void main(void)
{
    uint32_t pin = fifo_read(0);

    pins_mask(pin);
    pins_output(pin);

    for (;;) {
        pins_high(pin);
        wait_quantum();

        pins_low(pin);
        wait_quantum();
    }
}
```

```
python bioc.py square.c
```

That writes three files beside you.

| File | What it is |
|---|---|
| bio_square.h | The program as an array of words for bio_load_code_words in the Dabao SDK |
| bio_square.py | The same words as an array for baobio.Core in CircuitPython |
| bio_square.lst | Every word with its instruction, and what was rewritten |

Use -o for another folder and -n for another array name. An assembly file ending in .s is built the same way, and for assembly bioc only checks and reports, since hand written timing must not be changed behind your back.

## What a core program can call

| Call | What it does |
|---|---|
| fifo_read(n), fifo_write(n, value) | FIFOs 0 to 3. A read waits for a word and a write waits for room |
| wait_quantum() | Stops the core until its next quantum |
| pins_read() | The level of all 32 BIO pins |
| pins_mask(mask) | Which pins the calls below may change |
| pins_output(pins), pins_input(pins) | Direction |
| pins_high(pins), pins_low(pins), pins_write(levels) | Levels |
| event_mask, event_set, event_clear, event_read | The 24 event bits shared with the other cores and the host |
| clock_count(), wait_clock(target) | Clocks since the core started, and a wait on that count |
| core_id() | Which of the four cores this is |

A program is one C file with a main that never returns. Multiply, divide and remainder work. The core has 4096 bytes for code, data and stack together, and bioc refuses a program that leaves less than 256 bytes of stack.

## Setting up

bioc needs Python 3 and the RISC V compiler the Dabao SDK already uses. Put the compiler's bin folder on the PATH, or set CROSS to its prefix.

```
set CROSS=C:\Dabao-SDK\xpack-riscv-none-elf-gcc-15.2.0-1\bin\riscv-none-elf-
```

In an SDK example, keep the core programs in a folder named bio inside the example, since the SDK compiles every C file at the top of an example folder for the main CPU.

## Examples

| Folder | What it shows |
|---|---|
| serial | The serial port above, bytes arriving through bio_on_result |
| spi | An SPI master, mode 0, eight bits at a time, with MISO read back from MOSI |
| i2c | An I2C master at 100 kHz, open drain with drive and release, and a small device on a second core to talk to |
| servo | A servo pulse every 20 ms whose width is a shared variable, measured by a second core |
| mixed | An assembly square wave and a C edge counter started by the same call |
| blink2 | Two functions blinking PB2 and PB3 on two cores |
| cores | Three functions on three cores, the third counting the edges the other two make |
| double | The smallest program as a file of its own, a word in and twice the word out |
| square | A 200 kHz square wave on PB2 as a file of its own, measured by a second core |
| uart | A serial port from two program files |
| traps | Arithmetic full of the numbers a core misreads, run on a core and on the main CPU and compared |
| py_serial | The serial port as two Python functions, 28 characters sent and read back |
| py_spi | An SPI master in all four modes, with a second core taking each bit on the edge the mode calls for |
| py_i2c | An I2C master at 100 kHz and a device with four registers on a second core |
| py_onewire | A 1-Wire master, and a device on a second core that answers a reset, gives its number and keeps four bytes |
| py_ws2812 | WS2812 LEDs sent from shared memory, with a second core reading the pulses back |
| py_nec | NEC infrared remote codes sent and read |
| py_quad | A quadrature encoder counted into shared memory |
| py_cores | Python functions on three cores, the third counting the edges of the other two |
| py_servo | A servo pulse whose width is a word of shared memory |
| py_ps2 | A PS/2 keyboard read by a Python function |
| py_vga | A VGA picture from three Python functions |
| py_cfile | A C function in cores.c, started from CircuitPython |

The first seven are a single main.c each, with mixed keeping its assembly in bio. The next four have the core programs in bio and a main.c for the SDK, and double and square also have a code.py for CircuitPython. The last twelve are for CircuitPython, a code.py each, with py_cfile keeping its core function in cores.c. py_i2c needs PB2 wired to PB4 and PB3 to PB5, and py_onewire PB2 to PB4, each pair with a 4.7 k resistor to 3.3 V.

The i2c example needs PB2 wired to PB4 and PB3 to PB5 to reach its own test device. With a part on PB2 and PB3 in its place, leave out the second bio_run.

## Testing

```
python tests/test_consts.py
python tests/run_all.py C:\Dabao-SDK
python tests/run_py.py C:\Dabao-SDK firmware.elf
python tests/fuzz_core.py C:\Dabao-SDK 1000
python tests/fuzz_protocols.py C:\Dabao-SDK firmware.elf
```

The first checks about 400000 constants: each sequence bioc builds must give the right value with no word a core would misread. The second builds every example and runs it in the Baochip emulator, including the traps program left untouched, which must fail. For the i2c example the test script joins the two pin pairs the way the wires would. The third builds the twelve CircuitPython examples and runs them in the emulator on a CircuitPython firmware for the Dabao, given as its firmware.elf. For py_vga it checks the sync timing and the border of the picture on the emulator's monitor, and for py_ps2 it types on the emulator's keyboard.

fuzz_core.py makes random core functions out of sums, shifts, comparisons, ifs, loops, lists, tables and calls, full of the numbers a core misreads. Each one is built for a core and run in the emulator, and the same text is run as Python with every number held to 32 bits. The two have to give the same words. fuzz_protocols.py keeps the core functions of each protocol example and swaps the main program for one that sends random data at random speeds: bytes over the serial port at four speeds up to 1 Mbaud, SPI in the four modes at three speeds, I2C reads, writes and wrong addresses against a model of the device, 1-Wire, WS2812 frames, NEC codes, encoder turns, servo widths, keys typed on the emulator's keyboard, and a random VGA picture compared with the emulator's monitor pixel for pixel.

## Status

Everything below was run in the Baochip emulator. Nothing here has run on a Dabao board yet.

| Check | Result |
|---|---|
| Examples in the Baochip emulator | 11 of 11 |
| Serial text sent, received and delivered by interrupt | 23 of 23 characters |
| SPI bytes sent and read back | 6 of 6 |
| I2C register read, write, read back, and a write to an empty address refused | 4 of 4 |
| Servo pulse measured before and after the shared variable changes | 1500 us then 1000 us |
| Assembly square wave counted by a C function | 200 edges in 1 ms |
| Three functions on three cores, edges counted by the third | 10 and 5, as the pauses predict |
| Square wave frequency | 200000 Hz |
| Serial text through the two program files | 23 of 23 characters |
| Traps program against the main CPU, rewritten | 8 of 8 |
| Traps program against the main CPU, untouched | 0 of 8, the core never answers |
| CAN sender and receiver of Bao ECU through the assembly path | Same 92 and 161 words |
| On a Dabao board | Not run yet |
| double and square under CircuitPython in the emulator | 5 of 5, and 200000 Hz |
| py_serial, py_cfile and py_cores under CircuitPython in the emulator | 28 of 28, 6 of 6, 10 and 5 edges |
| py_spi in the four modes, data back and the far end's view | 24 of 24 |
| py_i2c register read, write, read back, and a write to an empty address refused | 4 of 4 |
| py_onewire reset answered, number read, four bytes kept and given back | 3 of 3 |
| py_ws2812 colours read back from the pulses | 8 of 8, a 0 high for 294 to 377 ns, a 1 for 677 to 786 ns, a bit every 1171 to 1323 ns |
| py_nec codes read back | 3 of 3 |
| py_quad position after five turns | 5 of 5 |
| py_servo through shared memory | 1500 us then 1000 us |
| py_ps2 with the emulator's keyboard typing ab | 1C F0 1C 32 F0 32 |
| py_vga on the emulator's monitor | Line 31.250 kHz, 525 lines, 59.524 Hz, picture border on the first and last rows and columns |
| fuzz_core.py, random Python core functions against Python, seeds 11 and 12 | 9983 of 9983 the same, 17 more refused for naming a number in the boot chain or key region |
| fuzz_protocols.py, three seeds for each of ten protocols | 30 of 30 runs with every answer right, 2908 answers in all |
| CircuitPython on a Dabao board | Not run yet |

## Limits

* Compiled C and Python are not timed to the clock. Edges that must be exact belong on a quantum, as in the square wave, or in assembly.
* The core's compressed instructions are not used, so a program is larger than it could be.
* One C file per program, and 64 bit arithmetic is not provided.
* The I2C master does not wait for a device that holds the clock low, and the SPI master is mode 0 only.
* bioc also keeps the words of a program clear of the SDK's forbidden address check, and refuses a program whose source names an address in the boot chain or the key region.
