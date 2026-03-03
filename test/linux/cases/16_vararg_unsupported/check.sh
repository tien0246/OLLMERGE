assert_ge "$(count_merged_defs "$CASE_LL")" "1" "${CASE_NAME} dispatcher"
assert_ge "$(func_body_count_substr "$CASE_LL" add_1 '@__ollmerge_merged_')" "1" "${CASE_NAME} add_1 wrapper"
assert_ge "$(func_body_count_substr "$CASE_LL" add_2 '@__ollmerge_merged_')" "1" "${CASE_NAME} add_2 wrapper"
assert_eq "$(func_body_count_substr "$CASE_LL" vadd '@__ollmerge_merged_')" "0" "${CASE_NAME} vadd untouched"