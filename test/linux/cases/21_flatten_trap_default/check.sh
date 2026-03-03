assert_ge "$(merged_body_count_substr "$CASE_LL" 'switch i64')" "1" "${CASE_NAME} switch i64"
assert_ge "$(merged_body_count_substr "$CASE_LL" '@llvm.trap(')" "1" "${CASE_NAME} trap default"