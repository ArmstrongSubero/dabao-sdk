/*
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * Pairing and key agreement for the CAN MAC key
 *
 * Each node signs with the P-256 key in its vault page.
 * Pairing stores the other node's public key in RRAM, once.
 * The nodes agree on a new key at each start and keep it in RAM.
 *
 *   HELLO  initiator    X25519 public key
 *   RESP   responder    X25519 public key and signature
 *   FIN    initiator    signature
 *   key = HMAC-SHA256(shared secret, label and both public keys)
 *
 * Sent on 0x3A4 by the engine and 0x3A5 by the cluster.
 * Byte 0 is the type in bits 7:5 and the segment in bits 4:0.
 */

#ifndef KEYM_H
#define KEYM_H

#include "hardware/sha.h"
#include "hardware/trng.h"
#include "hardware/pke.h"
#include "hardware/sign.h"
#include "hardware/rram.h"
#include "bao_keyvault.h"

#ifndef KEYM_BEFORE_OP
#define KEYM_BEFORE_OP()
#endif

#define KEYM_PAIR_BASE    0x603CA000U
#define KEYM_PAIR_MAGIC   0x31525042U

#define KEYM_MSG_PAIR     1U
#define KEYM_MSG_HELLO    2U
#define KEYM_MSG_RESP     3U
#define KEYM_MSG_FIN      4U
#define KEYM_MSG_UNPAIR   5U
#define KEYM_MSG_MAX      96U

#define KEYM_SEGS_PER_CALL   2U
#define KEYM_SEND_TRIES      20U
#define KEYM_RESP_WAIT       60U
#define KEYM_FIN_WAIT        100U
#define KEYM_HELLO_EVERY     50U
#define KEYM_ANSWER_EVERY    100U
#define KEYM_PAIR_WINDOW     500U
#define KEYM_PAIR_EVERY      50U

#define KEYM_EV_PAIRED        0x01U
#define KEYM_EV_KEY           0x02U
#define KEYM_EV_BAD_SIGNATURE 0x04U
#define KEYM_EV_PAIR_REFUSED  0x08U
#define KEYM_EV_UNPAIRED      0x10U
#define KEYM_EV_HW            0x20U

typedef enum
{
  KEYM_IDLE,
  KEYM_WAIT_RESP,
  KEYM_I_VERIFY,
  KEYM_I_SHARED,
  KEYM_I_SIGN,
  KEYM_R_KEYGEN,
  KEYM_R_SIGN,
  KEYM_WAIT_FIN,
  KEYM_R_VERIFY,
  KEYM_R_SHARED
} KeyM_StateType;

#if ECU_NODE == ECU_NODE_ENGINE
#define KEYM_TX_PDU  PDU_KEY_ENGINE
#define KEYM_RX_PDU  PDU_KEY_CLUSTER
#else
#define KEYM_TX_PDU  PDU_KEY_CLUSTER
#define KEYM_RX_PDU  PDU_KEY_ENGINE
#endif

static struct
{
  uint32 magic;
  uint8 peer[64];
  uint32 check;
} keym_pair;

static boolean keym_paired;
static uint8 keym_own_pub[64];
static boolean keym_identity;
static uint32 keym_events;
static uint32 keym_ticks;
static uint32 keym_keys_agreed;

static KeyM_StateType keym_state;
static uint32 keym_state_since;
static uint32 keym_last_hello;
static uint32 keym_last_answer;
static boolean keym_answered_once;
static boolean keym_hello_once;

static uint8 keym_priv[32];
static uint8 keym_eph[32];
static uint8 keym_peer_eph[32];
static uint8 keym_peer_sig[64];
static uint8 keym_shared[32];

static uint8 keym_tx[KEYM_MSG_MAX];
static uint8 keym_tx_type;
static uint8 keym_tx_len;
static uint8 keym_tx_seg;
static uint8 keym_tx_tries;

static uint8 keym_rx[KEYM_MSG_MAX];
static uint8 keym_rx_type;
static uint8 keym_rx_seg;
static uint8 keym_in[KEYM_MSG_MAX];
static uint8 keym_in_type;

#if ECU_NODE == ECU_NODE_ENGINE
static uint32 keym_pairing_until;
static uint32 keym_last_pair;
static boolean keym_forget_wanted;
static boolean keym_forget_sent;
#endif

static const uint8 keym_label[16] = {
  'B', 'a', 'o', 'E', 'C', 'U', ' ', 'k', 'e', 'y', ' ', 'v', '1', 0, 0, 0
};

static inline uint32 KeyM_TakeEvents(void)
{
  uint32 e = keym_events;

  keym_events = 0U;
  return e;
}

static inline uint8 KeyM_Length(uint8 type)
{
  switch (type)
  {
    case KEYM_MSG_PAIR:   return 64U;
    case KEYM_MSG_HELLO:  return 32U;
    case KEYM_MSG_RESP:   return 96U;
    case KEYM_MSG_FIN:    return 64U;
    case KEYM_MSG_UNPAIR: return 7U;
    default:              return 0U;
  }
}

static inline void KeyM_Copy(uint8 *to, const uint8 *from, uint32 n)
{
  while (n--)
  {
    *to++ = *from++;
  }
}

static inline boolean KeyM_Same(const uint8 *a, const uint8 *b, uint32 n)
{
  uint8 diff = 0U;

  while (n--)
  {
    diff |= (uint8)(*a++ ^ *b++);
  }
  return diff == 0U;
}

static inline void KeyM_Wipe(uint8 *p, uint32 n)
{
  volatile uint8 *v = p;

  while (n--)
  {
    *v++ = 0U;
  }
}

static inline uint32 KeyM_PairCheck(void)
{
  sha256_ctx_t ctx;
  uint8 digest[32];

  sha256_stream_init(&ctx);
  sha256_stream_update(&ctx, (const uint8 *)&keym_pair.magic, 4U);
  sha256_stream_update(&ctx, keym_pair.peer, 64U);
  sha256_stream_final(&ctx, digest);
  return ((uint32)digest[0] << 24) | ((uint32)digest[1] << 16)
         | ((uint32)digest[2] << 8) | digest[3];
}

static inline void KeyM_DropKey(void)
{
  KeyM_Wipe(ecu_key, sizeof(ecu_key));
  ecu_key_ready = 0U;
}

static inline void KeyM_StorePair(const uint8 *peer)
{
  keym_pair.magic = KEYM_PAIR_MAGIC;
  KeyM_Copy(keym_pair.peer, peer, 64U);
  keym_pair.check = KeyM_PairCheck();
  rram_write(KEYM_PAIR_BASE, (const uint8 *)&keym_pair, sizeof(keym_pair));
  keym_paired = TRUE;
  keym_events |= KEYM_EV_PAIRED;
}

static inline void KeyM_ClearPair(void)
{
  KeyM_Wipe((uint8 *)&keym_pair, sizeof(keym_pair));
  rram_write(KEYM_PAIR_BASE, (const uint8 *)&keym_pair, sizeof(keym_pair));
  if (keym_paired)
  {
    keym_events |= KEYM_EV_UNPAIRED;
  }
  keym_paired = FALSE;
  keym_state = KEYM_IDLE;
  KeyM_DropKey();
}

/* Reads the pairing and makes the vault key on the first start. */
static inline void KeyM_Init(void)
{
  trng_init();
  if (keyvault_status() == KEYVAULT_EMPTY)
  {
    keyvault_generate();
  }
  keym_identity = (keyvault_public_key(keym_own_pub) == KEYVAULT_OK);

  rram_read(KEYM_PAIR_BASE, (uint8 *)&keym_pair, sizeof(keym_pair));
  keym_paired = (keym_pair.magic == KEYM_PAIR_MAGIC
                 && keym_pair.check == KeyM_PairCheck());
  keym_state = KEYM_IDLE;
  ecu_key_ready = 0U;
}

static inline boolean KeyM_Send(uint8 type, const uint8 *data)
{
  if (keym_tx_type != 0U)
  {
    return FALSE;
  }
  keym_tx_len = KeyM_Length(type);
  KeyM_Copy(keym_tx, data, keym_tx_len);
  keym_tx_seg = 0U;
  keym_tx_tries = 0U;
  keym_tx_type = type;
  return TRUE;
}

static inline void KeyM_Pump(void)
{
  uint8 frame[8];
  PduInfoType out;
  uint32 sent;
  uint32 i;

  for (sent = 0U; sent < KEYM_SEGS_PER_CALL && keym_tx_type != 0U; sent++)
  {
    uint32 at = (uint32)keym_tx_seg * 7U;

    frame[0] = (uint8)((keym_tx_type << 5) | keym_tx_seg);
    for (i = 0U; i < 7U; i++)
    {
      frame[1U + i] = (at + i < keym_tx_len) ? keym_tx[at + i] : 0U;
    }
    out.SduDataPtr = frame;
    out.SduLength = 8U;
    if (CanIf_Transmit(KEYM_TX_PDU, &out) != E_OK)
    {
      if (++keym_tx_tries > KEYM_SEND_TRIES)
      {
        keym_tx_type = 0U;
      }
      return;
    }
    keym_tx_tries = 0U;
    keym_tx_seg++;
    if ((uint32)keym_tx_seg * 7U >= keym_tx_len)
    {
      keym_tx_type = 0U;
    }
  }
}

/* One segment from the other node. A whole message waits in keym_in. */
static inline void KeyM_RxIndication(PduIdType id, const PduInfoType *info)
{
  const uint8 *d = info->SduDataPtr;
  uint8 type = (uint8)(d[0] >> 5);
  uint8 seg = (uint8)(d[0] & 0x1FU);
  uint8 len = KeyM_Length(type);
  uint32 at = (uint32)seg * 7U;
  uint32 i;

  if (id != KEYM_RX_PDU || len == 0U || info->SduLength != 8U)
  {
    return;
  }
  if (seg == 0U)
  {
    keym_rx_type = type;
    keym_rx_seg = 0U;
  }
  if (type != keym_rx_type || seg != keym_rx_seg || at >= len)
  {
    keym_rx_type = 0U;
    return;
  }
  for (i = 0U; i < 7U && at + i < len; i++)
  {
    keym_rx[at + i] = d[1U + i];
  }
  keym_rx_seg++;
  if ((uint32)keym_rx_seg * 7U >= len)
  {
    if (keym_in_type == 0U)
    {
      KeyM_Copy(keym_in, keym_rx, len);
      keym_in_type = type;
    }
    keym_rx_type = 0U;
  }
}

/* What a node signs: both fresh keys and both identities. */
static inline void KeyM_Transcript(uint8 who, const uint8 *eph_i,
                                   const uint8 *eph_r, const uint8 *pub_i,
                                   const uint8 *pub_r, uint8 hash[32])
{
  sha256_ctx_t ctx;

  sha256_stream_init(&ctx);
  sha256_stream_update(&ctx, keym_label, sizeof(keym_label));
  sha256_stream_update(&ctx, &who, 1U);
  sha256_stream_update(&ctx, eph_i, 32U);
  sha256_stream_update(&ctx, eph_r, 32U);
  sha256_stream_update(&ctx, pub_i, 64U);
  sha256_stream_update(&ctx, pub_r, 64U);
  sha256_stream_final(&ctx, hash);
}

static inline boolean KeyM_FreshKey(void)
{
  uint32 words[8];

  if (trng_generate(words, 8U) != 0)
  {
    return FALSE;
  }
  KeyM_Copy(keym_priv, (const uint8 *)words, 32U);
  KeyM_Wipe((uint8 *)words, sizeof(words));
  KEYM_BEFORE_OP();
  return pke_x25519_public(keym_priv, keym_eph) == PKE_OK;
}

/* The shared secret, then the key from it. */
static inline boolean KeyM_Derive(const uint8 *eph_i, const uint8 *eph_r)
{
  uint8 msg[16U + 64U];
  uint8 mac[32];
  uint8 any = 0U;
  uint32 i;

  KEYM_BEFORE_OP();
  if (pke_x25519_shared(keym_priv, keym_peer_eph, keym_shared) != PKE_OK)
  {
    return FALSE;
  }
  for (i = 0U; i < 32U; i++)
  {
    any |= keym_shared[i];
  }
  if (any == 0U)
  {
    return FALSE;
  }
  KeyM_Copy(msg, keym_label, 16U);
  KeyM_Copy(&msg[16], eph_i, 32U);
  KeyM_Copy(&msg[48], eph_r, 32U);
  if (hmac_sha256(keym_shared, 32U, msg, sizeof(msg), mac) != 0)
  {
    return FALSE;
  }
  KeyM_Copy(ecu_key, mac, 16U);
  ecu_key_ready = 1U;
  keym_keys_agreed++;
  KeyM_Wipe(keym_shared, sizeof(keym_shared));
  KeyM_Wipe(keym_priv, sizeof(keym_priv));
  KeyM_Wipe(mac, sizeof(mac));
  SecOC_KeyChanged();
  keym_events |= KEYM_EV_KEY;
  return TRUE;
}

static inline void KeyM_Enter(KeyM_StateType state)
{
  keym_state = state;
  keym_state_since = keym_ticks;
}

static inline void KeyM_Fail(uint32 event)
{
  keym_events |= event;
  KeyM_Wipe(keym_priv, sizeof(keym_priv));
  KeyM_Enter(KEYM_IDLE);
}

static inline void KeyM_UnpairMac(uint8 mac7[7])
{
  static const uint8 text[13] = {
    'B', 'a', 'o', 'E', 'C', 'U', ' ', 'u', 'n', 'p', 'a', 'i', 'r'
  };
  uint8 mac[16] = { 0 };

  ecu_cmac(ecu_key, text, sizeof(text), mac);
  KeyM_Copy(mac7, mac, 7U);
}

static inline void KeyM_Message(uint8 type, const uint8 *m)
{
  if (type == KEYM_MSG_PAIR)
  {
#if ECU_NODE == ECU_NODE_ENGINE
    if (keym_pairing_until == 0U)
    {
      return;
    }
    KEYM_BEFORE_OP();
    if (ecdsa_check_public_key(PKE_SECP256R1, m) == SIGN_OK)
    {
      keym_pairing_until = 0U;
      KeyM_StorePair(m);
    }
#else
    if (keym_paired && !KeyM_Same(keym_pair.peer, m, 64U))
    {
      keym_events |= KEYM_EV_PAIR_REFUSED;
      return;
    }
    if (!keym_paired)
    {
      KEYM_BEFORE_OP();
      if (ecdsa_check_public_key(PKE_SECP256R1, m) != SIGN_OK)
      {
        keym_events |= KEYM_EV_PAIR_REFUSED;
        return;
      }
      KeyM_StorePair(m);
    }
    KeyM_Send(KEYM_MSG_PAIR, keym_own_pub);
#endif
    return;
  }

  if (!keym_paired || !keym_identity)
  {
    return;
  }

  if (type == KEYM_MSG_HELLO)
  {
#if ECU_NODE == ECU_NODE_ENGINE
    if (keym_state == KEYM_WAIT_RESP || keym_state == KEYM_I_VERIFY
        || keym_state == KEYM_I_SHARED || keym_state == KEYM_I_SIGN)
    {
      return;
    }
#endif
    if (keym_answered_once
        && keym_ticks - keym_last_answer < KEYM_ANSWER_EVERY)
    {
      return;
    }
    keym_answered_once = TRUE;
    keym_last_answer = keym_ticks;
    keym_tx_type = 0U;
    KeyM_Copy(keym_peer_eph, m, 32U);
    KeyM_Enter(KEYM_R_KEYGEN);
  }
  else if (type == KEYM_MSG_RESP && keym_state == KEYM_WAIT_RESP)
  {
    KeyM_Copy(keym_peer_eph, m, 32U);
    KeyM_Copy(keym_peer_sig, &m[32], 64U);
    KeyM_Enter(KEYM_I_VERIFY);
  }
  else if (type == KEYM_MSG_FIN && keym_state == KEYM_WAIT_FIN)
  {
    KeyM_Copy(keym_peer_sig, m, 64U);
    KeyM_Enter(KEYM_R_VERIFY);
  }
#if ECU_NODE != ECU_NODE_ENGINE
  else if (type == KEYM_MSG_UNPAIR && ecu_key_ready)
  {
    uint8 want[7];

    KeyM_UnpairMac(want);
    if (KeyM_Same(want, m, 7U))
    {
      KeyM_ClearPair();
    }
    else
    {
      keym_events |= KEYM_EV_BAD_SIGNATURE;
    }
  }
#endif
}

/* One step of an exchange: at most one public key operation. */
static inline void KeyM_Step(void)
{
  uint8 hash[32];
  uint8 out[KEYM_MSG_MAX];

  switch (keym_state)
  {
    case KEYM_WAIT_RESP:
      if (keym_ticks - keym_state_since > KEYM_RESP_WAIT)
      {
        KeyM_Fail(0U);
      }
      break;

    case KEYM_I_VERIFY:
      KeyM_Transcript('R', keym_eph, keym_peer_eph, keym_own_pub,
                      keym_pair.peer, hash);
      KEYM_BEFORE_OP();
      if (ecdsa_verify_hash(PKE_SECP256R1, keym_pair.peer, hash, 32U,
                            keym_peer_sig) != SIGN_OK)
      {
        KeyM_Fail(KEYM_EV_BAD_SIGNATURE);
        break;
      }
      KeyM_Enter(KEYM_I_SIGN);
      break;

    case KEYM_I_SIGN:
      KeyM_Transcript('I', keym_eph, keym_peer_eph, keym_own_pub,
                      keym_pair.peer, hash);
      KEYM_BEFORE_OP();
      if (keyvault_sign_hash(hash, out) != KEYVAULT_OK
          || !KeyM_Send(KEYM_MSG_FIN, out))
      {
        KeyM_Fail(KEYM_EV_HW);
        break;
      }
      KeyM_Enter(KEYM_I_SHARED);
      break;

    case KEYM_I_SHARED:
      if (!KeyM_Derive(keym_eph, keym_peer_eph))
      {
        KeyM_Fail(KEYM_EV_HW);
        break;
      }
      KeyM_Enter(KEYM_IDLE);
      break;

    case KEYM_R_KEYGEN:
      if (!KeyM_FreshKey())
      {
        KeyM_Fail(KEYM_EV_HW);
        break;
      }
      KeyM_Enter(KEYM_R_SIGN);
      break;

    case KEYM_R_SIGN:
      KeyM_Transcript('R', keym_peer_eph, keym_eph, keym_pair.peer,
                      keym_own_pub, hash);
      KeyM_Copy(out, keym_eph, 32U);
      KEYM_BEFORE_OP();
      if (keyvault_sign_hash(hash, &out[32]) != KEYVAULT_OK
          || !KeyM_Send(KEYM_MSG_RESP, out))
      {
        keym_answered_once = FALSE;
        KeyM_Fail(KEYM_EV_HW);
        break;
      }
      KeyM_Enter(KEYM_WAIT_FIN);
      break;

    case KEYM_WAIT_FIN:
      if (keym_ticks - keym_state_since > KEYM_FIN_WAIT)
      {
        KeyM_Fail(0U);
      }
      break;

    case KEYM_R_VERIFY:
      KeyM_Transcript('I', keym_peer_eph, keym_eph, keym_pair.peer,
                      keym_own_pub, hash);
      KEYM_BEFORE_OP();
      if (ecdsa_verify_hash(PKE_SECP256R1, keym_pair.peer, hash, 32U,
                            keym_peer_sig) != SIGN_OK)
      {
        KeyM_Fail(KEYM_EV_BAD_SIGNATURE);
        break;
      }
      KeyM_Enter(KEYM_R_SHARED);
      break;

    case KEYM_R_SHARED:
      if (!KeyM_Derive(keym_peer_eph, keym_eph))
      {
        KeyM_Fail(KEYM_EV_HW);
        break;
      }
      KeyM_Enter(KEYM_IDLE);
      break;

    default:
      break;
  }
}

#if ECU_NODE == ECU_NODE_ENGINE
/* Start pairing, only when parked */
static inline void KeyM_StartPairing(void)
{
  KeyM_ClearPair();
  keym_pairing_until = keym_ticks + KEYM_PAIR_WINDOW;
  keym_last_pair = keym_ticks - KEYM_PAIR_EVERY;
}

static inline void KeyM_Forget(void)
{
  keym_forget_wanted = TRUE;
  keym_forget_sent = FALSE;
}

static inline void KeyM_EngineJobs(void)
{
  uint8 mac7[7];

  if (keym_pairing_until != 0U)
  {
    if ((int32_t)(keym_ticks - keym_pairing_until) > 0)
    {
      keym_pairing_until = 0U;
    }
    else if (keym_identity
             && keym_ticks - keym_last_pair >= KEYM_PAIR_EVERY
             && KeyM_Send(KEYM_MSG_PAIR, keym_own_pub))
    {
      keym_last_pair = keym_ticks;
    }
  }

  if (keym_forget_wanted && keym_tx_type == 0U)
  {
    if (!keym_forget_sent && ecu_key_ready)
    {
      KeyM_UnpairMac(mac7);
      KeyM_Send(KEYM_MSG_UNPAIR, mac7);
      keym_forget_sent = TRUE;
    }
    else
    {
      keym_forget_wanted = FALSE;
      KeyM_ClearPair();
    }
  }
}
#endif

/* Every 10 ms. want_key: this node has no key it can use. */
static inline void KeyM_MainFunction(boolean want_key)
{
  uint8 type;

  keym_ticks++;

  type = keym_in_type;
  if (type != 0U)
  {
    KeyM_Message(type, keym_in);
    keym_in_type = 0U;
  }

#if ECU_NODE == ECU_NODE_ENGINE
  KeyM_EngineJobs();
#endif

  if (keym_state == KEYM_IDLE && want_key && keym_paired && keym_identity
      && keym_tx_type == 0U
      && (!keym_hello_once
          || keym_ticks - keym_last_hello >= KEYM_HELLO_EVERY))
  {
    if (KeyM_FreshKey() && KeyM_Send(KEYM_MSG_HELLO, keym_eph))
    {
      keym_hello_once = TRUE;
      keym_last_hello = keym_ticks;
      KeyM_Enter(KEYM_WAIT_RESP);
    }
  }
  else
  {
    KeyM_Step();
  }

  KeyM_Pump();
}

#endif
