assert_ge "$(count_merged_defs "$CASE_LL")" "1" "${CASE_NAME} dispatcher"
assert_eq "$(func_body_count_substr "$CASE_LL" escaped '@__ollmerge_merged_')" "0" "${CASE_NAME} escaped untouched"
assert_ge "$(func_body_count_substr "$CASE_LL" direct_a '@__ollmerge_merged_')" "1" "${CASE_NAME} direct_a wrapper"
assert_ge "$(func_body_count_substr "$CASE_LL" direct_b '@__ollmerge_merged_')" "1" "${CASE_NAME} direct_b wrapper"