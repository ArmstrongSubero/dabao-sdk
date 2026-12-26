/*
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * FreeRTOS port for the Baochip-1x, on top of the stock RISC-V port
 * Tick on the TickTimer alarm, stack check on every trap, fault reports,
 * delay_ms() and mini_printf() for tasks, tickless idle.
 *
 * Timer0 is free for the application, but it stops in WFI.
 * Use irq_set_handler() as usual. Do not call irq_init(), it turns
 * interrupts on before the scheduler is ready.
 */

#include "FreeRTOS.h"
#include "task.h"
#include "semphr.h"
#include "bao/stdlib.h"
#include "hardware/irq.h"
#include "hardware/regs/addressmap.h"
#include "hardware/regs/timer.h"

_Static_assert( ( 1000 % configTICK_RATE_HZ ) == 0,
                "configTICK_RATE_HZ must divide 1000. The tick comes from the millisecond TickTimer." );

#define portTICK_MS    ( 1000U / ( uint32_t ) configTICK_RATE_HZ )

/* 31 saved registers */
#define portFRAME_BYTES        124

/* Keep MPRV set and MPP below machine, or the block in crt0.S is off */
#define portMSTATUS_MPP        0x1800
#define portMSTATUS_MPRV       0x20000

/* SRAM is 2 MB on a 2 MB boundary, so bits above 21 are fixed */
#define portSRAM_SHIFT         21
#define portSRAM_NUMBER        776

_Static_assert( ( SRAM_BASE >> portSRAM_SHIFT ) == portSRAM_NUMBER,
                "portSRAM_NUMBER does not match SRAM_BASE." );

extern void freertos_risc_v_trap_handler( void );
extern void trap_dispatch( void );
void vPortTrapEntry( void );

static uint64_t s_next_tick_ms;

#if ( configUSE_MUTEXES == 1 )
    static SemaphoreHandle_t s_stdio_mutex;
#endif

/* xTaskGetHandle() needs strlen and the SDK's stdlib has none. */
__attribute__( ( weak ) ) size_t strlen( const char * pcString )
{
    size_t xLength = 0;

    while( pcString[ xLength ] != 0 )
    {
        xLength++;
    }

    return xLength;
}

static void prvHalt( void )
{
    __asm volatile ( "csrci mstatus, 8" );

    for( volatile int s_halt = 0; s_halt == 0; s_halt = 0 )
    {
    }
}

static int prvTaskContext( void )
{
    uint32_t ulStatus;

    __asm volatile ( "csrr %0, mstatus" : "=r" ( ulStatus ) );

    return ( xTaskGetSchedulerState() == taskSCHEDULER_RUNNING ) && ( ( ulStatus & 0x8U ) != 0U );
}

static void prvAlarmAt( uint64_t ullMs )
{
    TICKTIMER_EV_ENABLE = 0;
    TICKTIMER_MSLEEP_TARGET1 = ( uint32_t ) ( ullMs >> 32 );
    TICKTIMER_MSLEEP_TARGET0 = ( uint32_t ) ullMs;
    TICKTIMER_EV_PENDING = 1;
    memory_fence();
    TICKTIMER_EV_ENABLE = 1;
}

static void prvTickHandler( uint32_t ulPending )
{
    ( void ) ulPending;

    s_next_tick_ms += portTICK_MS;
    prvAlarmAt( s_next_tick_ms );

    if( xTaskIncrementTick() != pdFALSE )
    {
        vTaskSwitchContext();
    }
}

/*
 * mtvec points here. A trap turns the block in crt0.S off, so turn it on
 * again first. The stack is checked before the stock handler saves to it, a
 * bad one is reported from the interrupt stack.
 */
__attribute__( ( naked, aligned( 4 ) ) ) void vPortTrapEntry( void )
{
    __asm volatile (
        "csrw   mscratch, t0                    \n"
        "li     t0, %3                          \n"
        "csrc   mstatus, t0                     \n"
        "li     t0, %4                          \n"
        "csrs   mstatus, t0                     \n"
        "addi   t0, sp, -%0                     \n"
        "srli   t0, t0, %1                      \n"
        "addi   t0, t0, -%2                     \n"
        "bnez   t0, 1f                          \n"
        "csrr   t0, mscratch                    \n"
        "j      freertos_risc_v_trap_handler    \n"
        "1:                                     \n"
        "mv     a0, sp                          \n"
        "lw     sp, xISRStackTop                \n"
        "j      vPortStackLost                  \n"
        ::"i" ( portFRAME_BYTES ), "i" ( portSRAM_SHIFT ), "i" ( portSRAM_NUMBER ),
        "i" ( portMSTATUS_MPP ), "i" ( portMSTATUS_MPRV ) );
}

/* The runaway wrote over memory, so do not use kernel variables here */
__attribute__( ( used ) ) void vPortStackLost( uint32_t ulSp )
{
    uint32_t ulEpc;

    __asm volatile ( "csrr %0, mepc" : "=r" ( ulEpc ) );

    mini_printf( "\r\n*** STACK OVERFLOW *** sp=%08x mepc=%08x\r\n", ulSp, ulEpc );
    prvHalt();
}

/* The first task starts with ret and not mret, so clear MPP in its frame */
static void prvBlockInFirstTask( void )
{
    StackType_t * pxFrame = *( StackType_t ** ) xTaskGetCurrentTaskHandle();

    pxFrame[ 1 ] &= ~( ( StackType_t ) portMSTATUS_MPP );
}

void vPortSetupTimerInterrupt( void )
{
    #if ( configUSE_MUTEXES == 1 )
        s_stdio_mutex = xSemaphoreCreateMutex();
    #endif

    irq_set_handler( IRQ_TICKTIMER, prvTickHandler );
    __asm volatile ( "csrw mtvec, %0" ::"r" ( vPortTrapEntry ) );

    s_next_tick_ms = millis() + portTICK_MS;
    prvAlarmAt( s_next_tick_ms );

    irq_enable( IRQ_TICKTIMER );
    __asm volatile ( "csrs mie, %0" ::"r" ( 0x800 ) );

    prvBlockInFirstTask();
}

void freertos_risc_v_application_interrupt_handler( void )
{
    trap_dispatch();
}

void freertos_risc_v_application_exception_handler( void )
{
    uint32_t ulCause, ulEpc, ulTval;
    const char * pcName = pcTaskGetName( NULL );

    /* The kernel's own data may be what went wrong */
    if( ( ( uint32_t ) pcName >> portSRAM_SHIFT ) != portSRAM_NUMBER )
    {
        pcName = "?";
    }

    __asm volatile ( "csrr %0, mcause" : "=r" ( ulCause ) );
    __asm volatile ( "csrr %0, mepc" : "=r" ( ulEpc ) );
    __asm volatile ( "csrr %0, mtval" : "=r" ( ulTval ) );

    mini_printf( "\r\n*** TRAP *** mcause=%08x mepc=%08x mtval=%08x task=%s\r\n",
                 ulCause, ulEpc, ulTval, pcName );
    prvHalt();
}

void vPortAssertFailed( const char * pcFile,
                        int lLine )
{
    __asm volatile ( "csrci mstatus, 8" );
    mini_printf( "\r\nASSERT %s:%d\r\n", pcFile, lLine );
    prvHalt();
}

__attribute__( ( weak ) ) void vApplicationStackOverflowHook( TaskHandle_t xTask,
                                                              char * pcTaskName )
{
    ( void ) xTask;

    __asm volatile ( "csrci mstatus, 8" );
    mini_printf( "\r\nSTACK OVERFLOW in task %s\r\n", pcTaskName );
    prvHalt();
}

/*
 * Block the task, with one extra tick so it is never short.
 * Returns 0 outside a task and delay_ms() spins.
 */
int bao_rtos_delay_ms( uint32_t ulMs )
{
    if( ( ulMs == 0U ) || ( prvTaskContext() == 0 ) )
    {
        return 0;
    }

    vTaskDelay( ( TickType_t ) ( ( ulMs + portTICK_MS - 1U ) / portTICK_MS ) + 1U );
    return 1;
}

/* Lock around mini_printf() so lines from two tasks do not mix */
void bao_rtos_stdio_lock( void )
{
    #if ( configUSE_MUTEXES == 1 )
        if( ( s_stdio_mutex != NULL ) && ( prvTaskContext() != 0 ) )
        {
            ( void ) xSemaphoreTake( s_stdio_mutex, portMAX_DELAY );
        }
    #endif
}

void bao_rtos_stdio_unlock( void )
{
    #if ( configUSE_MUTEXES == 1 )
        if( ( s_stdio_mutex != NULL ) && ( prvTaskContext() != 0 ) &&
            ( xSemaphoreGetMutexHolder( s_stdio_mutex ) == xTaskGetCurrentTaskHandle() ) )
        {
            ( void ) xSemaphoreGive( s_stdio_mutex );
        }
    #endif
}

#if ( configUSE_TICKLESS_IDLE == 1 )

/*
 * Sleep in WFI until the next tick the kernel needs, then step it by the
 * ticks that went by. The last one is left for the alarm interrupt.
 */
    void vPortSuppressTicksAndSleep( uint32_t ulExpectedIdleTime )
    {
        uint64_t ullLast, ullTarget, ullNow;
        uint32_t ulDone;

        __asm volatile ( "csrci mstatus, 8" );

        if( eTaskConfirmSleepModeStatus() == eAbortSleep )
        {
            __asm volatile ( "csrsi mstatus, 8" );
            return;
        }

        ullLast = s_next_tick_ms - portTICK_MS;
        ullTarget = ullLast + ( ( uint64_t ) ulExpectedIdleTime * portTICK_MS );
        prvAlarmAt( ullTarget );

        configPRE_SLEEP_PROCESSING( ulExpectedIdleTime );
        __asm volatile ( "wfi" );
        configPOST_SLEEP_PROCESSING( ulExpectedIdleTime );

        ullNow = millis();

        if( ullNow >= ullTarget )
        {
            ulDone = ulExpectedIdleTime - 1U;
            s_next_tick_ms = ullTarget;
        }
        else
        {
            ulDone = ( uint32_t ) ( ( ullNow - ullLast ) / portTICK_MS );
            s_next_tick_ms = ullLast + ( ( uint64_t ) ( ulDone + 1U ) * portTICK_MS );
            prvAlarmAt( s_next_tick_ms );
        }

        vTaskStepTick( ( TickType_t ) ulDone );
        __asm volatile ( "csrsi mstatus, 8" );
    }

#endif /* configUSE_TICKLESS_IDLE */
