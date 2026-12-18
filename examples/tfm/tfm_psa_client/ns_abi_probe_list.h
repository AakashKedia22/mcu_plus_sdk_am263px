/*
 * List of ABI facts shared between the HSM (TF-M, GCC, Cortex-M4) and the R5F
 * (TI Arm Clang, Cortex-R5). X(group, name, expression). Include with X
 * defined. Groups: MBOX needs tfm_ns_mailbox.h, CRYPTO needs tfm_crypto_defs.h
 * and psa/crypto.h, ITS needs psa/internal_trusted_storage.h; a group whose
 * headers are not available in a build is reported as 0xFFFFFFFF ("n/a").
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

/* ---- configuration that decides the layout ---- */
X(MBOX, cfg_NUM_MAILBOX_QUEUE_SLOT,      NUM_MAILBOX_QUEUE_SLOT)
X(MBOX, cfg_PSA_MAX_IOVEC,               PSA_MAX_IOVEC)
X(MBOX, cfg_MAILBOX_IS_UNCACHED_S,       NSABI_CFG_UNCACHED_S)
X(MBOX, cfg_MAILBOX_IS_UNCACHED_NS,      NSABI_CFG_UNCACHED_NS)
X(MBOX, cfg_TFM_MULTI_CORE_NS_OS,        NSABI_CFG_NS_OS)
X(MBOX, cfg_NS_OS_MAILBOX_THREAD,        NSABI_CFG_NS_OS_THREAD)
X(MBOX, cfg_TFM_MULTI_CORE_TEST,         NSABI_CFG_TEST)

/* ---- the shared queue: struct ns_mailbox_queue_t ---- */
X(MBOX, sizeof_ns_mailbox_queue_t,       sizeof(struct ns_mailbox_queue_t))
X(MBOX, alignof_ns_mailbox_queue_t,      _Alignof(struct ns_mailbox_queue_t))
X(MBOX, off_queue_status,                offsetof(struct ns_mailbox_queue_t, status))
X(MBOX, off_queue_slots,                 offsetof(struct ns_mailbox_queue_t, slots))
X(MBOX, off_queue_slots_ns,              offsetof(struct ns_mailbox_queue_t, slots_ns))
X(MBOX, off_queue_empty_slots,           offsetof(struct ns_mailbox_queue_t, empty_slots))
X(MBOX, off_queue_is_full,               offsetof(struct ns_mailbox_queue_t, is_full))
X(MBOX, sizeof_ns_mailbox_slot_t,        sizeof(struct ns_mailbox_slot_t))

X(MBOX, sizeof_mailbox_status_t,         sizeof(struct mailbox_status_t))
X(MBOX, off_status_pend_slots,           offsetof(struct mailbox_status_t, pend_slots))
X(MBOX, off_status_replied_slots,        offsetof(struct mailbox_status_t, replied_slots))

X(MBOX, sizeof_mailbox_slot_t,           sizeof(struct mailbox_slot_t))
X(MBOX, alignof_mailbox_slot_t,          _Alignof(struct mailbox_slot_t))
X(MBOX, off_slot_msg,                    offsetof(struct mailbox_slot_t, msg))
X(MBOX, off_slot_reply,                  offsetof(struct mailbox_slot_t, reply))

X(MBOX, sizeof_mailbox_msg_t,            sizeof(struct mailbox_msg_t))
X(MBOX, off_msg_call_type,               offsetof(struct mailbox_msg_t, call_type))
X(MBOX, off_msg_params,                  offsetof(struct mailbox_msg_t, params))
X(MBOX, off_msg_client_id,               offsetof(struct mailbox_msg_t, client_id))

X(MBOX, sizeof_psa_client_params_t,      sizeof(struct psa_client_params_t))
X(MBOX, off_call_handle,                 offsetof(struct psa_client_params_t, psa_call_params.handle))
X(MBOX, off_call_type,                   offsetof(struct psa_client_params_t, psa_call_params.type))
X(MBOX, off_call_in_vec,                 offsetof(struct psa_client_params_t, psa_call_params.in_vec))
X(MBOX, off_call_in_len,                 offsetof(struct psa_client_params_t, psa_call_params.in_len))
X(MBOX, off_call_out_vec,                offsetof(struct psa_client_params_t, psa_call_params.out_vec))
X(MBOX, off_call_out_len,                offsetof(struct psa_client_params_t, psa_call_params.out_len))
X(MBOX, off_connect_version,             offsetof(struct psa_client_params_t, psa_connect_params.version))

X(MBOX, sizeof_mailbox_reply_t,          sizeof(struct mailbox_reply_t))
X(MBOX, off_reply_return_val,            offsetof(struct mailbox_reply_t, return_val))
X(MBOX, off_reply_out_vec_len,           offsetof(struct mailbox_reply_t, out_vec_len))

X(MBOX, sizeof_psa_invec,                sizeof(psa_invec))
X(MBOX, off_invec_len,                   offsetof(psa_invec, len))
X(MBOX, sizeof_psa_outvec,               sizeof(psa_outvec))
X(MBOX, off_outvec_len,                  offsetof(psa_outvec, len))
X(MBOX, sizeof_size_t,                   sizeof(size_t))
X(MBOX, sizeof_psa_handle_t,             sizeof(psa_handle_t))
X(MBOX, sizeof_bool,                     sizeof(bool))

/* ---- crypto service wire structs ---- */
X(CRYPTO, sizeof_tfm_crypto_pack_iovec,  sizeof(struct tfm_crypto_pack_iovec))
X(CRYPTO, alignof_tfm_crypto_pack_iovec, _Alignof(struct tfm_crypto_pack_iovec))
X(CRYPTO, off_iov_key_id,                offsetof(struct tfm_crypto_pack_iovec, key_id))
X(CRYPTO, off_iov_alg,                   offsetof(struct tfm_crypto_pack_iovec, alg))
X(CRYPTO, off_iov_op_handle,             offsetof(struct tfm_crypto_pack_iovec, op_handle))
X(CRYPTO, off_iov_ad_length,             offsetof(struct tfm_crypto_pack_iovec, ad_length))
X(CRYPTO, off_iov_plaintext_length,      offsetof(struct tfm_crypto_pack_iovec, plaintext_length))
X(CRYPTO, off_iov_aead_in,               offsetof(struct tfm_crypto_pack_iovec, aead_in))
X(CRYPTO, off_iov_function_id,           offsetof(struct tfm_crypto_pack_iovec, function_id))
X(CRYPTO, off_iov_step,                  offsetof(struct tfm_crypto_pack_iovec, step))
X(CRYPTO, off_iov_capacity,              offsetof(struct tfm_crypto_pack_iovec, capacity))
X(CRYPTO, off_iov_value,                 offsetof(struct tfm_crypto_pack_iovec, value))
X(CRYPTO, sizeof_aead_pack_input,        sizeof(struct tfm_crypto_aead_pack_input))
X(CRYPTO, sizeof_psa_key_attributes_t,   sizeof(psa_key_attributes_t))
X(CRYPTO, alignof_psa_key_attributes_t,  _Alignof(psa_key_attributes_t))
X(CRYPTO, sizeof_psa_key_id_t,           sizeof(psa_key_id_t))
X(CRYPTO, sizeof_psa_algorithm_t,        sizeof(psa_algorithm_t))
X(CRYPTO, sizeof_psa_status_t,           sizeof(psa_status_t))
X(CRYPTO, sizeof_psa_key_type_t,         sizeof(psa_key_type_t))
X(CRYPTO, sizeof_psa_cipher_op_t,        sizeof(psa_cipher_operation_t))
X(CRYPTO, sizeof_psa_hash_op_t,          sizeof(psa_hash_operation_t))
X(CRYPTO, sizeof_psa_mac_op_t,           sizeof(psa_mac_operation_t))
X(CRYPTO, sizeof_psa_aead_op_t,          sizeof(psa_aead_operation_t))
X(CRYPTO, sizeof_psa_kdf_op_t,           sizeof(psa_key_derivation_operation_t))
X(CRYPTO, TFM_CRYPTO_GENERATE_RANDOM_SID_v, TFM_CRYPTO_GENERATE_RANDOM_SID)
X(CRYPTO, TFM_CRYPTO_IMPORT_KEY_SID_v,   TFM_CRYPTO_IMPORT_KEY_SID)
X(CRYPTO, TFM_CRYPTO_ASYMMETRIC_SIGN_HASH_SID_v, TFM_CRYPTO_ASYMMETRIC_SIGN_HASH_SID)
X(CRYPTO, TFM_CRYPTO_KEY_DERIVATION_OUTPUT_BYTES_SID_v, TFM_CRYPTO_KEY_DERIVATION_OUTPUT_BYTES_SID)

/* ---- ITS ---- */
X(ITS, sizeof_psa_storage_info_t,        sizeof(struct psa_storage_info_t))
X(ITS, off_info_capacity,                offsetof(struct psa_storage_info_t, capacity))
X(ITS, off_info_size,                    offsetof(struct psa_storage_info_t, size))
X(ITS, off_info_flags,                   offsetof(struct psa_storage_info_t, flags))
X(ITS, sizeof_psa_storage_uid_t,         sizeof(psa_storage_uid_t))
