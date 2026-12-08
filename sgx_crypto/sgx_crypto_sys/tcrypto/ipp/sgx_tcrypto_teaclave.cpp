/*
 * Copyright (C) 2011-2021 Intel Corporation. All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 *
 *   * Redistributions of source code must retain the above copyright
 *     notice, this list of conditions and the following disclaimer.
 *   * Redistributions in binary form must reproduce the above copyright
 *     notice, this list of conditions and the following disclaimer in
 *     the documentation and/or other materials provided with the
 *     distribution.
 *   * Neither the name of Intel Corporation nor the names of its
 *     contributors may be used to endorse or promote products derived
 *     from this software without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
 * "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
 * LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
 * A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
 * OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
 * SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
 * LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
 * DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
 * THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 * (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
 * OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 *
 */


/*
 * Teaclave additions to Intel's sgx_tcrypto.
 *
 * Every other file in this directory is Intel SGX SDK 2.31 sdk/tlibcrypto/ipp
 * unchanged; keep it that way so the next SDK update is a copy. The functions
 * below are the teaclave API on top of it: the teaclave names for Intel
 * functions, and the streaming AES-GCM decryption Intel does not provide.
 */

#include "sgx_tcrypto.h"
#include "ippcp.h"
#include "ipp_wrapper.h"
#include "stdlib.h"
#include "string.h"
#include <limits.h>

/* AES-GCM state for streaming encryption or decryption: Intel's enc_init
 * (GCMInit, noise setup, GCMStart) is direction-agnostic. */
sgx_status_t sgx_aes_gcm128_init(const uint8_t *key, const uint8_t *iv, uint32_t iv_len, const uint8_t *aad,
    uint32_t aad_len, sgx_aes_state_handle_t* aes_gcm_state)
{
    return sgx_aes_gcm128_enc_init(key, iv, iv_len, aad, aad_len, aes_gcm_state);
}

sgx_status_t sgx_aes_gcm128_dec_update(uint8_t *p_src, uint32_t src_len,
    uint8_t *p_dst, sgx_aes_state_handle_t aes_gcm_state)
{
    if ((aes_gcm_state == NULL) || (p_src == NULL) || (p_dst == NULL) || (src_len >= INT_MAX) || (src_len == 0))
    {
        return SGX_ERROR_INVALID_PARAMETER;
    }
    if (ippsAES_GCMDecrypt(p_src, p_dst, src_len, (IppsAES_GCMState*)aes_gcm_state) != ippStsNoErr) {
        return SGX_ERROR_UNEXPECTED;
    }
    return SGX_SUCCESS;
}

sgx_status_t sgx_aes_gcm128_dec_verify_mac(uint8_t *mac, sgx_aes_state_handle_t aes_gcm_state)
{
    if ((mac == NULL) || (aes_gcm_state == NULL))
    {
        return SGX_ERROR_INVALID_PARAMETER;
    }
    uint8_t l_tag[SGX_AESGCM_MAC_SIZE];
    IppStatus status = ippsAES_GCMGetTag(l_tag, SGX_AESGCM_MAC_SIZE, (IppsAES_GCMState*)aes_gcm_state);
    if (status != ippStsNoErr) {
        return SGX_ERROR_UNEXPECTED;
    }

    if (consttime_memequal(mac, &l_tag, SGX_AESGCM_MAC_SIZE) == 0)
    {
        memset_s(&l_tag, SGX_AESGCM_MAC_SIZE, 0, SGX_AESGCM_MAC_SIZE);
        return SGX_ERROR_MAC_MISMATCH;
    }

    memset_s(&l_tag, SGX_AESGCM_MAC_SIZE, 0, SGX_AESGCM_MAC_SIZE);
    return SGX_SUCCESS;
}

/* HMAC-SHA256: teaclave names for Intel's sgx_hmac256_* (same signatures). */
sgx_status_t sgx_hmac_sha256_init(const unsigned char *p_key, int key_len, sgx_hmac_state_handle_t *p_hmac_handle)
{
    return sgx_hmac256_init(p_key, key_len, p_hmac_handle);
}

sgx_status_t sgx_hmac_sha256_update(const uint8_t *p_src, int src_len, sgx_hmac_state_handle_t hmac_handle)
{
    return sgx_hmac256_update(p_src, src_len, hmac_handle);
}

sgx_status_t sgx_hmac_sha256_final(unsigned char *p_hash, int hash_len, sgx_hmac_state_handle_t hmac_handle)
{
    return sgx_hmac256_final(p_hash, hash_len, hmac_handle);
}

sgx_status_t sgx_hmac_sha256_close(sgx_hmac_state_handle_t hmac_handle)
{
    return sgx_hmac256_close(hmac_handle);
}

/* Untrusted (ucrypto) build only: the trts provides these in the enclave.
 * Teaclave code that lived in sgx_tcrypto_common.cpp before it became
 * Intel's 2.31 file again, unchanged. */
#include "errno.h"

#ifdef _UCRYPTO_
/*
 * __memset_vp is a volatile pointer to a function.
 * It is initialised to point to memset, and should never be changed.
 */
static void * (* const volatile __memset_vp)(void *, int, size_t)
    = (memset);

#undef memset_s /* in case it was defined as a macro */

int memset_s(void *s, size_t smax, int c, size_t n)
{
    int err = 0;

    if (s == NULL) {
        err = EINVAL;
        goto out;
    }

    if (n > smax) {
        err = EOVERFLOW;
        n = smax;
    }

    /* Calling through a volatile pointer should never be optimised away. */
    (*__memset_vp)(s, c, n);

    out:
    if (err == 0)
        return 0;
    else {
        errno = err;
        /* XXX call runtime-constraint handler */
        return err;
    }
}

int consttime_memequal(const void *b1, const void *b2, size_t len)
{
	const unsigned char *c1 =  (const unsigned char *)b1, *c2 =  (const unsigned char *)b2;
	unsigned int res = 0;

	while (len--)
		res |= *c1++ ^ *c2++;

	/*
	 * Map 0 to 1 and [1, 256) to 0 using only constant-time
	 * arithmetic.
	 *
	 * This is not simply `!res' because although many CPUs support
	 * branchless conditional moves and many compilers will take
	 * advantage of them, certain compilers generate branches on
	 * certain CPUs for `!res'.
	 */
	return (1 & ((res - 1) >> 8));
}

#endif
