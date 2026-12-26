/*
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * Bao Fleet device client
 *
 *   FLEET_STATE_BASE           "BFC1", length, certificate DER
 *   FLEET_STATE_BASE + 0x1000  "BFS1", staged release, image size
 *   FLEET_STAGE_BASE           staged release image
 *
 * Each request opens its own TLS connection.
 */

#include <stdint.h>
#include <stddef.h>
#include "bao.h"
#include "hardware/rram.h"
#include "hardware/sha.h"
#include "hardware/sign.h"
#include "hardware/trng.h"
#include "bao_keyvault.h"
#include "fleet_link.h"
#include "fleet_client.h"

#include "mbedtls/ssl.h"
#include "mbedtls/ctr_drbg.h"
#include "mbedtls/entropy.h"
#include "mbedtls/x509_crt.h"
#include "mbedtls/pk.h"
#include "mbedtls/ecp.h"
#include "mbedtls/memory_buffer_alloc.h"
#include "mbedtls/error.h"

#define CERT_MAGIC      0x31434642u   /* "BFC1" */
#define STAGED_MAGIC    0x31534642u   /* "BFS1" */
#define CERT_MAX        2048u
#define STAGED_REC      (FLEET_STATE_BASE + 0x1000u)

#define REL_MAGIC       0x554F4142u   /* "BAOU" */
#define REL_HDR         16u
#define REL_SIG         64u

#define HEAP_SIZE       (96u * 1024u)
#define IO_TIMEOUT_MS   20000u

static uint8_t s_heap[HEAP_SIZE] __attribute__((aligned(8)));
static const fleet_config_t *s_cfg;
static mbedtls_entropy_context s_entropy;
static mbedtls_ctr_drbg_context s_drbg;
static mbedtls_x509_crt s_root;
static const char *s_error = "";
static char s_answer[160];

typedef struct {
    mbedtls_ssl_context ssl;
    mbedtls_ssl_config conf;
    mbedtls_x509_crt own;
    mbedtls_pk_context pk;
    int open;
} tls_t;

/* What an HTTP answer's body goes to: a small buffer, or the staging slot. */
typedef struct {
    uint8_t *buf;
    uint32_t max;
    uint32_t len;
    int to_stage;
    sha256_ctx_t sha;
} sink_t;

static sink_t sink_buf(void *buf, uint32_t max)
{
    sink_t k;
    uint8_t *z = (uint8_t *)&k;

    for (uint32_t i = 0; i < sizeof(k); i++)
        z[i] = 0;
    k.buf = (uint8_t *)buf;
    k.max = max;
    return k;
}

const char *fleet_last_error(void)
{
    return s_error;
}

static uint32_t rd32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void wr32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

static void to_hex(const uint8_t *p, uint32_t n, char *out)
{
    static const char hex[] = "0123456789abcdef";

    for (uint32_t i = 0; i < n; i++) {
        out[2 * i] = hex[p[i] >> 4];
        out[2 * i + 1] = hex[p[i] & 15u];
    }
    out[2 * n] = 0;
}

static uint32_t append(char *dst, uint32_t at, uint32_t max, const char *s)
{
    while (*s && at + 1 < max)
        dst[at++] = *s++;
    dst[at] = 0;
    return at;
}

static uint32_t append_uint(char *dst, uint32_t at, uint32_t max, uint32_t v)
{
    char tmp[11];
    int t = 0;

    do {
        tmp[t++] = (char)('0' + v % 10u);
        v /= 10u;
    } while (v);
    while (t && at + 1 < max)
        dst[at++] = tmp[--t];
    dst[at] = 0;
    return at;
}

static int bio_send(void *ctx, const unsigned char *buf, size_t len)
{
    (void)ctx;
    if (fleet_link_send(buf, (uint32_t)len) != FLEET_LINK_OK)
        return MBEDTLS_ERR_SSL_INTERNAL_ERROR;
    return (int)len;
}

static int bio_recv(void *ctx, unsigned char *buf, size_t len)
{
    (void)ctx;
    int n = fleet_link_recv(buf, (uint32_t)len, IO_TIMEOUT_MS);
    if (n == FLEET_LINK_RECV_CLOSED)
        return 0;
    if (n == 0)
        return MBEDTLS_ERR_SSL_TIMEOUT;
    if (n < 0)
        return MBEDTLS_ERR_SSL_INTERNAL_ERROR;
    return n;
}

int fleet_init(const fleet_config_t *cfg)
{
    static const char pers[] = "bao fleet";

    s_cfg = cfg;
    mbedtls_memory_buffer_alloc_init(s_heap, sizeof(s_heap));
    trng_init();
    fleet_link_init();

    mbedtls_entropy_init(&s_entropy);
    mbedtls_ctr_drbg_init(&s_drbg);
    if (mbedtls_ctr_drbg_seed(&s_drbg, mbedtls_entropy_func, &s_entropy,
                              (const unsigned char *)pers, sizeof(pers) - 1) != 0) {
        s_error = "random generator did not start";
        return FLEET_ERR_KEY;
    }

    mbedtls_x509_crt_init(&s_root);
    if (mbedtls_x509_crt_parse_der(&s_root, cfg->root_ca, cfg->root_ca_len) != 0) {
        s_error = "root CA does not parse";
        return FLEET_ERR_TLS;
    }
    return FLEET_OK;
}

int fleet_identity(char serial[17])
{
    uint8_t pub[64];
    uint8_t h[32];
    sha256_ctx_t ctx;

    if (keyvault_status() == KEYVAULT_EMPTY && keyvault_generate() != KEYVAULT_OK) {
        s_error = "could not make the device key";
        return FLEET_ERR_KEY;
    }
    if (keyvault_public_key(pub) != KEYVAULT_OK) {
        s_error = "key vault has no good key";
        return FLEET_ERR_KEY;
    }
    sha256_stream_init(&ctx);
    sha256_stream_update(&ctx, pub, 64);
    sha256_stream_final(&ctx, h);
    to_hex(h, 8, serial);
    return FLEET_OK;
}

static const uint8_t *stored_cert(uint32_t *len)
{
    const uint8_t *rec = (const uint8_t *)FLEET_STATE_BASE;
    uint32_t n = rd32(rec + 4);

    if (rd32(rec) != CERT_MAGIC || n == 0 || n > CERT_MAX)
        return 0;
    *len = n;
    return rec + 8;
}

int fleet_enrolled(void)
{
    uint32_t n;

    return stored_cert(&n) != 0;
}

static void tls_close(tls_t *t)
{
    if (t->open) {
        mbedtls_ssl_close_notify(&t->ssl);
        fleet_link_close();
    }
    mbedtls_ssl_free(&t->ssl);
    mbedtls_ssl_config_free(&t->conf);
    mbedtls_x509_crt_free(&t->own);
    mbedtls_pk_free(&t->pk);
    t->open = 0;
}

static int own_key(tls_t *t)
{
    static const uint8_t one[32] = { [31] = 1 };
    uint8_t pt[65];
    uint32_t len;
    const uint8_t *der = stored_cert(&len);

    if (!der)
        return FLEET_ERR_NOT_ENROLLED;
    if (mbedtls_x509_crt_parse_der(&t->own, der, len) != 0)
        return FLEET_ERR_NOT_ENROLLED;

    pt[0] = 0x04;
    if (keyvault_public_key(pt + 1) != KEYVAULT_OK)
        return FLEET_ERR_KEY;

    if (mbedtls_pk_setup(&t->pk, mbedtls_pk_info_from_type(MBEDTLS_PK_ECKEY)) != 0)
        return FLEET_ERR_KEY;
    mbedtls_ecp_keypair *kp = mbedtls_pk_ec(t->pk);
    mbedtls_ecp_point q;
    mbedtls_ecp_point_init(&q);
    int rc = mbedtls_ecp_read_key(MBEDTLS_ECP_DP_SECP256R1, kp, one, sizeof(one));
    if (rc == 0)
        rc = mbedtls_ecp_point_read_binary(&kp->MBEDTLS_PRIVATE(grp), &q, pt, sizeof(pt));
    if (rc == 0)
        rc = mbedtls_ecp_set_public_key(MBEDTLS_ECP_DP_SECP256R1, kp, &q);
    mbedtls_ecp_point_free(&q);
    if (rc != 0)
        return FLEET_ERR_KEY;

    if (mbedtls_ssl_conf_own_cert(&t->conf, &t->own, &t->pk) != 0)
        return FLEET_ERR_TLS;
    return FLEET_OK;
}

static int tls_open(tls_t *t, int with_cert)
{
    int rc;

    mbedtls_ssl_init(&t->ssl);
    mbedtls_ssl_config_init(&t->conf);
    mbedtls_x509_crt_init(&t->own);
    mbedtls_pk_init(&t->pk);
    t->open = 0;

    if (mbedtls_ssl_config_defaults(&t->conf, MBEDTLS_SSL_IS_CLIENT,
                                    MBEDTLS_SSL_TRANSPORT_STREAM,
                                    MBEDTLS_SSL_PRESET_DEFAULT) != 0)
        return FLEET_ERR_TLS;
    mbedtls_ssl_conf_authmode(&t->conf, MBEDTLS_SSL_VERIFY_REQUIRED);
    mbedtls_ssl_conf_ca_chain(&t->conf, &s_root, 0);
    mbedtls_ssl_conf_rng(&t->conf, mbedtls_ctr_drbg_random, &s_drbg);

    if (with_cert) {
        rc = own_key(t);
        if (rc != FLEET_OK) {
            s_error = rc == FLEET_ERR_NOT_ENROLLED ? "not enrolled" : "device key not usable";
            return rc;
        }
    }

    if (mbedtls_ssl_setup(&t->ssl, &t->conf) != 0 ||
        mbedtls_ssl_set_hostname(&t->ssl, s_cfg->host) != 0)
        return FLEET_ERR_TLS;
    mbedtls_ssl_set_bio(&t->ssl, 0, bio_send, bio_recv, 0);

    if (fleet_link_open(s_cfg->host, s_cfg->port) != FLEET_LINK_OK) {
        s_error = "bridge could not connect";
        return FLEET_ERR_LINK;
    }
    t->open = 1;

    do {
        rc = mbedtls_ssl_handshake(&t->ssl);
    } while (rc == MBEDTLS_ERR_SSL_WANT_READ || rc == MBEDTLS_ERR_SSL_WANT_WRITE);
    if (rc != 0) {
        uint32_t flags = mbedtls_ssl_get_verify_result(&t->ssl);
        s_error = (flags != 0 && flags != (uint32_t)-1) ? "server certificate not trusted"
                                                        : "TLS handshake failed";
        return FLEET_ERR_TLS;
    }
    return FLEET_OK;
}

static int tls_write_all(tls_t *t, const uint8_t *p, uint32_t len)
{
    while (len) {
        int n = mbedtls_ssl_write(&t->ssl, p, len);
        if (n == MBEDTLS_ERR_SSL_WANT_READ || n == MBEDTLS_ERR_SSL_WANT_WRITE)
            continue;
        if (n <= 0)
            return FLEET_ERR_LINK;
        p += n;
        len -= (uint32_t)n;
    }
    return FLEET_OK;
}

static int sink_put(sink_t *k, const uint8_t *p, uint32_t n)
{
    if (k->to_stage) {
        if (k->len + n > FLEET_STAGE_MAX)
            return FLEET_ERR_IMAGE;
        if (rram_write(FLEET_STAGE_BASE + k->len, p, n) != 0)
            return FLEET_ERR_STORAGE;
        sha256_stream_update(&k->sha, p, n);
    } else {
        if (k->len + n > k->max)
            return FLEET_ERR_REPLY;
        for (uint32_t i = 0; i < n; i++)
            k->buf[k->len + i] = p[i];
    }
    k->len += n;
    return FLEET_OK;
}

/* Read an HTTP answer into the sink. Returns the status or a FLEET_ERR. */
static int read_answer(tls_t *t, sink_t *body)
{
    static uint8_t chunk[2048];
    char head[768];
    uint32_t hlen = 0;
    int status = 0;
    uint32_t want = 0xFFFFFFFFu;
    int in_body = 0;

    for (;;) {
        int n = mbedtls_ssl_read(&t->ssl, chunk, sizeof(chunk));
        if (n == MBEDTLS_ERR_SSL_WANT_READ || n == MBEDTLS_ERR_SSL_WANT_WRITE)
            continue;
        if (n == MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY || n == 0)
            break;
        if (n < 0)
            return FLEET_ERR_LINK;

        uint32_t at = 0;
        while (!in_body && at < (uint32_t)n) {
            if (hlen + 1 >= sizeof(head))
                return FLEET_ERR_REPLY;
            head[hlen++] = (char)chunk[at++];
            head[hlen] = 0;
            if (hlen >= 4 && head[hlen - 4] == '\r' && head[hlen - 3] == '\n' &&
                head[hlen - 2] == '\r' && head[hlen - 1] == '\n') {
                in_body = 1;
                if (hlen < 12 || head[0] != 'H' || head[8] != ' ')
                    return FLEET_ERR_REPLY;
                status = (head[9] - '0') * 100 + (head[10] - '0') * 10 + (head[11] - '0');
                for (uint32_t i = 0; i + 16 < hlen; i++) {
                    if (head[i] == '\n' && (head[i + 1] == 'C' || head[i + 1] == 'c') &&
                        (head[i + 9] == 'L' || head[i + 9] == 'l') && head[i + 15] == ':') {
                        uint32_t j = i + 16;
                        want = 0;
                        while (head[j] == ' ')
                            j++;
                        while (head[j] >= '0' && head[j] <= '9')
                            want = want * 10u + (uint32_t)(head[j++] - '0');
                    }
                }
            }
        }
        if (in_body && at < (uint32_t)n) {
            uint32_t take = (uint32_t)n - at;
            if (want != 0xFFFFFFFFu && body->len + take > want)
                take = want - body->len;
            int rc = sink_put(body, chunk + at, take);
            if (rc != FLEET_OK)
                return rc;
        }
        if (in_body && want != 0xFFFFFFFFu && body->len >= want)
            break;
    }
    if (!in_body)
        return FLEET_ERR_REPLY;
    if (want != 0xFFFFFFFFu && body->len != want)
        return FLEET_ERR_LINK;
    return status;
}

/* One request on its own connection. */
static int request(int with_cert, const char *method, const char *path,
                   const uint8_t *body, uint32_t body_len, sink_t *answer)
{
    tls_t t;
    char req[256];
    uint32_t n = 0;
    int rc;

    rc = tls_open(&t, with_cert);
    if (rc != FLEET_OK) {
        tls_close(&t);
        return rc;
    }

    n = append(req, n, sizeof(req), method);
    n = append(req, n, sizeof(req), " ");
    n = append(req, n, sizeof(req), path);
    n = append(req, n, sizeof(req), " HTTP/1.1\r\nHost: ");
    n = append(req, n, sizeof(req), s_cfg->host);
    n = append(req, n, sizeof(req), "\r\nConnection: close\r\nContent-Type: text/plain\r\n"
                                    "Content-Length: ");
    n = append_uint(req, n, sizeof(req), body_len);
    n = append(req, n, sizeof(req), "\r\n\r\n");

    rc = tls_write_all(&t, (const uint8_t *)req, n);
    if (rc == FLEET_OK && body_len)
        rc = tls_write_all(&t, body, body_len);
    if (rc == FLEET_OK)
        rc = read_answer(&t, answer);
    if (rc < 0)
        s_error = "connection dropped or reply damaged";
    tls_close(&t);
    return rc;
}

static void note_answer(sink_t *k, const char *fallback)
{
    uint32_t i;

    for (i = 0; i < k->len && i + 1 < sizeof(s_answer) && k->buf[i] != '\n'; i++)
        s_answer[i] = (char)k->buf[i];
    s_answer[i] = 0;
    s_error = i ? s_answer : fallback;
}

int fleet_enroll(const char *code)
{
    uint8_t pub[64];
    uint8_t key[32];
    uint8_t mac[32];
    uint8_t h[32];
    uint8_t sig[64];
    char serial[17];
    char msg[16 + 64];
    char text[420];
    uint8_t reply[CERT_MAX];
    sha256_ctx_t sha;
    hmac_sha256_ctx_t hm;
    uint32_t n = 0;
    int rc;

    rc = fleet_identity(serial);
    if (rc != FLEET_OK)
        return rc;
    keyvault_public_key(pub);

    char up[24];
    uint32_t cl = 0;
    for (; code[cl] && cl < sizeof(up) - 1; cl++)
        up[cl] = (code[cl] >= 'a' && code[cl] <= 'z') ? (char)(code[cl] - 32) : code[cl];
    up[cl] = 0;

    for (uint32_t i = 0; i < 16u; i++)
        msg[i] = serial[i];
    for (uint32_t i = 0; i < 64u; i++)
        msg[16 + i] = (char)pub[i];

    sha256_stream_init(&sha);
    sha256_stream_update(&sha, (const uint8_t *)up, cl);
    sha256_stream_final(&sha, key);
    hmac_sha256_init(&hm, key, 32);
    hmac_sha256_update(&hm, (const uint8_t *)msg, sizeof(msg));
    hmac_sha256_final(&hm, mac);

    sha256_stream_init(&sha);
    sha256_stream_update(&sha, (const uint8_t *)"BAOFLEET ENROLL", 15);
    sha256_stream_update(&sha, (const uint8_t *)msg, sizeof(msg));
    sha256_stream_final(&sha, h);
    if (keyvault_sign_hash(h, sig) != KEYVAULT_OK) {
        s_error = "key vault would not sign";
        return FLEET_ERR_KEY;
    }

    char hex[129];
    n = append(text, n, sizeof(text), "serial ");
    n = append(text, n, sizeof(text), serial);
    to_hex(pub, 64, hex);
    n = append(text, n, sizeof(text), "\npub ");
    n = append(text, n, sizeof(text), hex);
    to_hex(sig, 64, hex);
    n = append(text, n, sizeof(text), "\npop ");
    n = append(text, n, sizeof(text), hex);
    to_hex(mac, 32, hex);
    n = append(text, n, sizeof(text), "\nmac ");
    n = append(text, n, sizeof(text), hex);
    n = append(text, n, sizeof(text), "\n");

    sink_t answer = sink_buf(reply, sizeof(reply));
    rc = request(0, "POST", "/device/v1/enroll", (const uint8_t *)text, n, &answer);
    if (rc < 0)
        return rc;
    if (rc != 200) {
        note_answer(&answer, "enrollment refused");
        return FLEET_ERR_REFUSED;
    }

    /* The server is already trusted, so check only that the key is ours */
    mbedtls_x509_crt check;
    uint8_t pt[65];
    size_t ptlen = 0;
    int bad;

    mbedtls_x509_crt_init(&check);
    bad = mbedtls_x509_crt_parse_der(&check, reply, answer.len) != 0 ||
          mbedtls_pk_get_type(&check.pk) != MBEDTLS_PK_ECKEY ||
          mbedtls_ecp_point_write_binary(&mbedtls_pk_ec(check.pk)->MBEDTLS_PRIVATE(grp),
                                         &mbedtls_pk_ec(check.pk)->MBEDTLS_PRIVATE(Q),
                                         MBEDTLS_ECP_PF_UNCOMPRESSED, &ptlen, pt,
                                         sizeof(pt)) != 0 ||
          ptlen != sizeof(pt) || pt[0] != 0x04;
    for (uint32_t i = 0; !bad && i < 64u; i++)
        if (pt[1 + i] != pub[i])
            bad = 1;
    mbedtls_x509_crt_free(&check);
    if (bad) {
        s_error = "certificate from server is not for this board";
        return FLEET_ERR_REPLY;
    }

    uint8_t rec[8];
    wr32(rec, CERT_MAGIC);
    wr32(rec + 4, answer.len);
    if (rram_write(FLEET_STATE_BASE + 8, reply, answer.len) != 0 ||
        rram_write(FLEET_STATE_BASE, rec, 8) != 0) {
        s_error = "could not store the certificate";
        return FLEET_ERR_STORAGE;
    }
    s_error = "enrolled";
    return FLEET_OK;
}

static uint32_t staged_version(void)
{
    const uint8_t *rec = (const uint8_t *)STAGED_REC;

    return rd32(rec) == STAGED_MAGIC ? rd32(rec + 4) : 0;
}

static uint32_t field(const char *text, uint32_t len, const char *name, char *out, uint32_t max)
{
    uint32_t nl = 0;

    while (name[nl])
        nl++;
    for (uint32_t i = 0; i + nl < len; i++) {
        if ((i == 0 || text[i - 1] == '\n') && text[i + nl] == ' ') {
            uint32_t k = 0;
            while (k < nl && text[i + k] == name[k])
                k++;
            if (k == nl) {
                uint32_t j = i + nl + 1, o = 0;
                while (j < len && text[j] != '\n' && o + 1 < max)
                    out[o++] = text[j++];
                out[o] = 0;
                return o;
            }
        }
    }
    out[0] = 0;
    return 0;
}

static uint32_t to_uint(const char *s)
{
    uint32_t v = 0;

    while (*s >= '0' && *s <= '9')
        v = v * 10u + (uint32_t)(*s++ - '0');
    return v;
}

static int check_staged(uint32_t size, uint32_t offered)
{
    const uint8_t *img = (const uint8_t *)FLEET_STAGE_BASE;

    if (size < REL_HDR + REL_SIG || rd32(img) != REL_MAGIC)
        return FLEET_ERR_IMAGE;
    uint32_t version = rd32(img + 4);
    uint32_t len = rd32(img + 8);
    if (version != offered || REL_HDR + len + REL_SIG != size)
        return FLEET_ERR_IMAGE;
    if (ed25519_verify(s_cfg->release_pub, img, REL_HDR + len, img + REL_HDR + len) != SIGN_OK)
        return FLEET_ERR_IMAGE;
    return FLEET_OK;
}

int fleet_check(const char *status, fleet_result_t *res)
{
    char text[200];
    char val[80];
    uint8_t digest[32];
    char hex[65];
    int rc;

    res->offered = 0;
    res->staged = staged_version();
    res->heartbeat = FLEET_ERR_LINK;

    sink_t man = sink_buf(text, sizeof(text) - 1);
    rc = request(1, "GET", "/device/v1/manifest", 0, 0, &man);
    if (rc < 0)
        return rc;
    if (rc != 200) {
        note_answer(&man, "manifest refused");
        return FLEET_ERR_REFUSED;
    }
    text[man.len] = 0;

    field(text, man.len, "release", val, sizeof(val));
    res->offered = to_uint(val);
    field(text, man.len, "size", val, sizeof(val));
    uint32_t size = to_uint(val);
    field(text, man.len, "sha256", hex, sizeof(hex));

    if (res->offered > s_cfg->running_version && res->offered > res->staged) {
        char path[40];
        uint32_t n = append(path, 0, sizeof(path), "/device/v1/image/");
        append_uint(path, n, sizeof(path), res->offered);

        if (size == 0 || size > FLEET_STAGE_MAX) {
            s_error = "release too large for the staging slot";
            return FLEET_ERR_IMAGE;
        }

        /* Clear the old record first, so half an image never looks valid */
        uint8_t rec[12] = { 0 };
        if (rram_write(STAGED_REC, rec, sizeof(rec)) != 0) {
            s_error = "could not clear the staging record";
            return FLEET_ERR_STORAGE;
        }
        res->staged = 0;

        sink_t img = sink_buf(0, 0);
        img.to_stage = 1;
        sha256_stream_init(&img.sha);
        rc = request(1, "GET", path, 0, 0, &img);
        if (rc < 0)
            return rc;
        if (rc != 200) {
            s_error = "download refused";
            return FLEET_ERR_REFUSED;
        }
        sha256_stream_final(&img.sha, digest);
        char got[65];
        to_hex(digest, 32, got);
        uint32_t same = img.len == size;
        for (uint32_t i = 0; i < 64u; i++)
            if (got[i] != hex[i])
                same = 0;
        if (!same) {
            s_error = "download damaged";
            return FLEET_ERR_IMAGE;
        }
        if (check_staged(img.len, res->offered) != FLEET_OK) {
            s_error = "release signature or header bad, refused";
            return FLEET_ERR_IMAGE;
        }

        wr32(rec, STAGED_MAGIC);
        wr32(rec + 4, res->offered);
        wr32(rec + 8, img.len);
        if (rram_write(STAGED_REC, rec, sizeof(rec)) != 0) {
            s_error = "could not store the staging record";
            return FLEET_ERR_STORAGE;
        }
        res->staged = res->offered;
    }

    uint32_t n = append(text, 0, sizeof(text), "version ");
    n = append_uint(text, n, sizeof(text), s_cfg->running_version);
    n = append(text, n, sizeof(text), "\nstaged ");
    n = append_uint(text, n, sizeof(text), res->staged);
    n = append(text, n, sizeof(text), "\nstatus ");
    n = append(text, n, sizeof(text), status);
    n = append(text, n, sizeof(text), "\n");

    char reply[32];
    sink_t hb = sink_buf(reply, sizeof(reply));
    rc = request(1, "POST", "/device/v1/heartbeat", (const uint8_t *)text, n, &hb);
    res->heartbeat = rc == 200 ? FLEET_OK : (rc < 0 ? rc : FLEET_ERR_REFUSED);
    if (rc != 200 && rc > 0)
        note_answer(&hb, "heartbeat refused");
    else if (rc == 200)
        s_error = "ok";
    return FLEET_OK;
}
