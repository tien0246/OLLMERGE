assert_ge "$(merged_body_count_substr "$CASE_LL" '@ping(')" "3" "${CASE_NAME} ping calls"
assert_eq "$(log_flatten_field_value "$CASE_LOG" shape_merged_groups)" "0" "${CASE_NAME} shape_merged_groups"