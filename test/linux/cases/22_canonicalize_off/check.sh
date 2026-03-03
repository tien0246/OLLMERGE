assert_ge "$(count_merged_defs "$CASE_LL")" "1" "${CASE_NAME} dispatcher"
assert_eq "$(log_field_value "$CASE_LOG" deep_canonicalize)" "off" "${CASE_NAME} deep_canonicalize"