// 免输码的一次性加密连接；不认证设备身份。/ One-time encrypted connection without a code or device authentication.
#include "read_sync_secure.h"
#include <stdlib.h>
#include <string.h>
#include "lwip/def.h"
#include "psa/crypto.h"

#define HELLO "MOGO-RS2-KEY"
#define PUBLIC_KEY_SIZE 65
#define TAG_SIZE 16

bool rs_pair(rs_link_t* l, bool host) {
    if (psa_crypto_init() != PSA_SUCCESS) return false;
    const psa_algorithm_t alg = PSA_ALG_KEY_AGREEMENT(PSA_ALG_ECDH, PSA_ALG_HKDF(PSA_ALG_SHA_256));
    psa_key_derivation_operation_t kdf = PSA_KEY_DERIVATION_OPERATION_INIT;
    psa_key_attributes_t attrs = PSA_KEY_ATTRIBUTES_INIT;
    psa_key_id_t ephemeral = 0;
    uint8_t hello[2][sizeof(HELLO) + PUBLIC_KEY_SIZE] = { 0 };
    uint8_t* own = hello[host];
    uint8_t* peer = hello[!host];
    size_t n = 0;
    bool ok = false;

    psa_set_key_type(&attrs, PSA_KEY_TYPE_ECC_KEY_PAIR(PSA_ECC_FAMILY_SECP_R1));
    psa_set_key_bits(&attrs, 256);
    psa_set_key_usage_flags(&attrs, PSA_KEY_USAGE_DERIVE);
    psa_set_key_algorithm(&attrs, alg);
    memcpy(own, HELLO, sizeof(HELLO));
    if (psa_generate_key(&attrs, &ephemeral) != PSA_SUCCESS ||
        psa_export_public_key(ephemeral, own + sizeof(HELLO), PUBLIC_KEY_SIZE, &n) != PSA_SUCCESS ||
        n != PUBLIC_KEY_SIZE)
        goto end;
    if ((!host && !l->io(l->fd, own, sizeof(hello[0]), true)) ||
        !l->io(l->fd, peer, sizeof(hello[0]), false) || memcmp(peer, HELLO, sizeof(HELLO)) ||
        peer[sizeof(HELLO)] != 4 || !memcmp(own, peer, sizeof(hello[0])))
        goto end;

    // 约定加入方公钥在前；PSA 校验对端曲线点并直接派生 AES 密钥。
    // Put the joiner's key first; PSA validates the peer point and derives the AES key directly.
    if (psa_key_derivation_setup(&kdf, alg) != PSA_SUCCESS ||
        psa_key_derivation_key_agreement(&kdf, PSA_KEY_DERIVATION_INPUT_SECRET, ephemeral,
                                         peer + sizeof(HELLO), PUBLIC_KEY_SIZE) != PSA_SUCCESS ||
        psa_key_derivation_input_bytes(&kdf, PSA_KEY_DERIVATION_INPUT_INFO, (const uint8_t*)hello,
                                       sizeof(hello)) != PSA_SUCCESS ||
        (host && !l->io(l->fd, own, sizeof(hello[0]), true)))
        goto end;
    psa_reset_key_attributes(&attrs);
    psa_set_key_type(&attrs, PSA_KEY_TYPE_AES);
    psa_set_key_bits(&attrs, 256);
    psa_set_key_usage_flags(&attrs, PSA_KEY_USAGE_ENCRYPT | PSA_KEY_USAGE_DECRYPT);
    psa_set_key_algorithm(&attrs, PSA_ALG_GCM);
    ok = psa_key_derivation_output_key(&attrs, &kdf, &l->key) == PSA_SUCCESS;
    if (ok) {
        l->host = host;
        l->offer_structural_positions = true;
        l->tx_seq = l->rx_seq = 1;
    }
end:
    psa_reset_key_attributes(&attrs);
    psa_key_derivation_abort(&kdf);
    psa_destroy_key(ephemeral);
    return ok;
}

bool rs_message(rs_link_t* l, void* data, size_t len, bool writing) {
    uint32_t* seq = writing ? &l->tx_seq : &l->rx_seq;
    if (!l->key || !*seq || !len || len > RS_FRAME) return false;
    size_t n = len + TAG_SIZE, olen = 0;
    uint8_t* cipher = malloc(n);
    if (!cipher) return false;
    // 双向使用不同的 nonce 前缀；计数器回绕后不再发送该方向的帧。
    // Separate nonce prefixes by direction; refuse further frames after counter wrap.
    uint8_t nonce[12] = { writing ? l->host : !l->host };
    uint32_t counter = htonl((*seq)++);
    uint32_t size = writing ? htonl(n) : 0;
    memcpy(nonce + 8, &counter, sizeof(counter));
    bool ok;
    if (writing) {
        ok = psa_aead_encrypt(l->key, PSA_ALG_GCM, nonce, sizeof(nonce), NULL, 0, data, len, cipher,
                              n, &olen) == PSA_SUCCESS &&
             olen == n && l->io(l->fd, &size, sizeof(size), true) && l->io(l->fd, cipher, n, true);
    } else {
        ok = l->io(l->fd, &size, sizeof(size), false) && ntohl(size) == n &&
             l->io(l->fd, cipher, n, false) &&
             psa_aead_decrypt(l->key, PSA_ALG_GCM, nonce, sizeof(nonce), NULL, 0, cipher, n, data,
                              len, &olen) == PSA_SUCCESS &&
             olen == len;
    }
    free(cipher);
    return ok;
}

void rs_link_close(rs_link_t* l) {
    if (l->key) psa_destroy_key(l->key);
    l->key = l->tx_seq = l->rx_seq = 0;
}
