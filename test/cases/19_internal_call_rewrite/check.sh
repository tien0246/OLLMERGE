assert_ge "$(count_merged_defs "$CASE_LL")" "1" "${CASE_NAME} dispatcher"
assert_ge "$(merged_body_count_substr "$CASE_LL" '@__ollmerge_merged_0(')" "1" "${CASE_NAME} internal dispatcher call"
assert_eq "$(merged_body_count_substr "$CASE_LL" '@leaf(')" "0" "${CASE_NAME} direct leaf call removed"
assert_eq "$(merged_body_count_substr "$CASE_LL" '@mid(')" "0" "${CASE_NAME} direct mid call removed"