assert_eq "$(merged_body_count_substr "$CASE_LL" '@ping(')" "1" "${CASE_NAME} ping calls"
assert_ge "$(log_flatten_field_value "$CASE_LOG" shape_merged_groups)" "1" "${CASE_NAME} shape_merged_groups"