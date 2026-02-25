assert_ge "$(count_merged_defs "$CASE_LL")" "1" "${CASE_NAME} dispatcher"
assert_ge "$(log_flatten_field_value "$CASE_LOG" shape_bucket_candidates)" "1" "${CASE_NAME} shape_bucket_candidates"