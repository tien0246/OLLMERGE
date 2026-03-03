assert_ge "$(count_merged_defs "$CASE_LL")" "1" "${CASE_NAME} dispatcher"
assert_eq "$(log_flatten_field_value "$CASE_LOG" shape_merged_groups)" "0" "${CASE_NAME} shape_merged_groups"
assert_eq "$(log_flatten_field_value "$CASE_LOG" shape_bucket_candidates)" "0" "${CASE_NAME} shape_bucket_candidates"