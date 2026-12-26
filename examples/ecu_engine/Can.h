/**
 * @file Can.h
 * CAN driver of the Bao ECU, on top of bio_can.h
 * Define CAN_RX_FROM_QUEUE and call Can_RxService from a timer interrupt
 * when the main loop can be busy for longer than a frame.
 *
 * Armstrong Subero 2026
 */
#ifndef CAN_H
#define CAN_H

#include "ComStack_Cfg.h"
#include "hardware/bio_can.h"

static uint32 can_tx_frames;
static uint32 can_tx_failed;
static uint32 can_rx_frames;

static inline Std_ReturnType Can_Init(uint32 tx_pin, uint32 rx_pin,
                                      uint32 bitrate)
{
  return bio_can_init(tx_pin, rx_pin, bitrate) == 0 ? E_OK : E_NOT_OK;
}

static inline Std_ReturnType Can_Write(uint32 can_id, const uint8 *data,
                                       uint8 length)
{
  if (bio_can_send(can_id, data, length) != BIO_CAN_OK)
  {
    can_tx_failed++;
    return E_NOT_OK;
  }
  can_tx_frames++;
  CanIf_TxConfirmation(can_id);
  return E_OK;
}

/* For a timer interrupt: moves waiting frames out of the controller. */
static inline void Can_RxService(void)
{
  bio_can_service();
}

static inline void Can_MainFunction_Read(void)
{
  bio_can_frame_t f;

#ifdef CAN_RX_FROM_QUEUE
  while (bio_can_get(&f))
#else
  while (bio_can_receive(&f))
#endif
  {
    can_rx_frames++;
    if (!f.rtr)
    {
      CanIf_RxIndication(f.id, f.data, (uint8)f.dlc);
    }
  }
}

#endif
