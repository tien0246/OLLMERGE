assert_eq "$(count_merged_defs "$CASE_LL")" "3" "${CASE_NAME} exact dispatcher count"
assert_ge "$(func_body_count_substr "$CASE_LL" f0 '@__ollmerge_merged_')" "1" "${CASE_NAME} f0 wrapper"
assert_ge "$(func_body_count_substr "$CASE_LL" f6 '@__ollmerge_merged_')" "1" "${CASE_NAME} f6 wrapper"
assert_eq "$(func_body_count_substr "$CASE_LL" main '@__ollmerge_merged_')" "0" "${CASE_NAME} main untouched"