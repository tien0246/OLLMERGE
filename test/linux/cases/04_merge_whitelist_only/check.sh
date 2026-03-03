assert_ge "$(count_merged_defs "$CASE_LL")" "1" "${CASE_NAME} dispatcher"
assert_ge "$(func_body_count_substr "$CASE_LL" add '@__ollmerge_merged_')" "1" "${CASE_NAME} add wrapper"
assert_ge "$(func_body_count_substr "$CASE_LL" sub '@__ollmerge_merged_')" "1" "${CASE_NAME} sub wrapper"
assert_eq "$(func_body_count_substr "$CASE_LL" main '@__ollmerge_merged_')" "0" "${CASE_NAME} main untouched"