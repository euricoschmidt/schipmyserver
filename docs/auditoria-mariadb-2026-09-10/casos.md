<!--
  Copyright (c) 1988 Eurico Schmidt <euricosalvesschmidt@gmail.com>
  Todos os direitos reservados. All rights reserved.
  Documentacao proprietaria e confidencial.
-->

# Inventário completo dos casos MariaDB

Gerado de `resultados.json`. O JSON preserva todos os passos; os resumos abaixo são abreviados.
MATCH compara somente as dimensões observadas. SAME_ERROR_CODE não prova igualdade de SQLSTATE/mensagem.

| Caso | Área | Classificação principal | MariaDB | Schip |
|---|---|---|---|---|
| precedence | expressions | MATCH | [[['number', '7']]] | [[['number', '7']]] |
| unary | expressions | MATCH | [[['number', '6']]] | [[['number', '6']]] |
| division | expressions | MATCH | [[['number', '2.5']]] | [[['number', '2.5']]] |
| zero_division | expressions | WARNINGS | [[None]] | [[None]] |
| zero_division_table | expressions_table | WARNINGS | [[None]] | [[None]] |
| null_or | expressions | MATCH | [[['number', '1']]] | [[['number', '1']]] |
| null_and | expressions | MATCH | [[['number', '0']]] | [[['number', '0']]] |
| null_not | expressions | MATCH | [[None]] | [[None]] |
| not_in_null | expressions | MATCH | [[None]] | [[None]] |
| null_compare | expressions | MATCH | [[None]] | [[None]] |
| large_integer | expressions | METADATA | [[['number', '9007199254740993']]] | [[['number', '9007199254740993']]] |
| large_integer_add | expressions | MATCH | [[['number', '9007199254740994']]] | [[['number', '9007199254740994']]] |
| large_integer_add_table | expressions_table | MATCH | [[['number', '9007199254740994']]] | [[['number', '9007199254740994']]] |
| decimal_sum | expressions | MATCH | [[['number', '0.3']]] | [[['number', '0.3']]] |
| decimal_round | expressions | MATCH | [[['number', '1.24']]] | [[['number', '1.24']]] |
| decimal_round_table | expressions_table | MATCH | [[['number', '1.24']]] | [[['number', '1.24']]] |
| coalesce_empty | expressions | MATCH | [[['text', '']]] | [[['text', '']]] |
| coalesce_empty_table | expressions_table | MATCH | [[['text', '']]] | [[['text', '']]] |
| concat_null | expressions | MATCH | [[None]] | [[None]] |
| concat_null_table | expressions_table | MATCH | [[None]] | [[None]] |
| case_lazy | expressions | MATCH | [[['number', '7']]] | [[['number', '7']]] |
| cast_bad_integer | expressions | WARNINGS | [[['number', '0']]] | [[['number', '0']]] |
| cast_bad_integer_table | expressions_table | WARNINGS | [[['number', '0']]] | [[['number', '0']]] |
| cast_null | expressions | MATCH | [[None]] | [[None]] |
| length_utf8 | expressions | MATCH | [[['number', '6']]] | [[['number', '6']]] |
| length_utf8_table | expressions_table | MATCH | [[['number', '6']]] | [[['number', '6']]] |
| char_length_utf8 | expressions | MATCH | [[['number', '4']]] | [[['number', '4']]] |
| substring_standard | expressions | MATCH | [[['text', 'bcd']]] | [[['text', 'bcd']]] |
| trim_standard | expressions | MATCH | [[['text', 'abc']]] | [[['text', 'abc']]] |
| extract_year | expressions | MATCH | [[['number', '2024']]] | [[['number', '2024']]] |
| nullif | expressions | MATCH | [[None]] | [[None]] |
| greatest_null | expressions | MATCH | [[None]] | [[None]] |
| concat_operator | expressions | WARNINGS | [[['number', '0']]] | [[['number', '0']]] |
| scientific | expressions | MATCH | [[['number', '0.001']]] | [[['number', '0.001']]] |
| string_quote | expressions | MATCH | [[['text', "a'b"]]] | [[['text', "a'b"]]] |
| negative_mod | expressions | MATCH | [[['number', '-1']]] | [[['number', '-1']]] |
| nested_comment | lexical_binding | SAME_ERROR_CODE | (1064, "You have an error in your SQL syntax; check the manual that corresponds to your MariaDB server version for the right syntax to use near 'outer */ 7 AS v' at line 1");  | (1064, "expressao esperada: 'outer'");  |
| comment_unclosed | lexical_binding | SAME_ERROR_CODE | (1064, "You have an error in your SQL syntax; check the manual that corresponds to your MariaDB server version for the right syntax to use near '/* unclosed' at line 1");  | (1064, 'FROM esperado');  |
| string_unclosed | lexical_binding | SAME_ERROR_CODE | (1064, "You have an error in your SQL syntax; check the manual that corresponds to your MariaDB server version for the right syntax to use near ''abc' at line 1");  | (1064, "expressao esperada: 'abcECT'");  |
| dash_arithmetic | lexical_binding | MATCH | [[['number', '7']]] | [[['number', '7']]] |
| trailing_garbage | lexical_binding | SAME_ERROR_CODE | (1064, "You have an error in your SQL syntax; check the manual that corresponds to your MariaDB server version for the right syntax to use near 'nonsense' at line 1");  | (1064, "nao suportado a partir de 'nonsense'");  |
| duplicate_alias | lexical_binding | MATCH | [[['number', '1'], ['number', '1']]] | [[['number', '1'], ['number', '1']]] |
| missing_column | lexical_binding | SAME_ERROR_CODE | (1054, "Unknown column 'missing' in 'SELECT'");  | (1054, "campo nao encontrado: 'ca_a.missing'");  |
| missing_rhs_column | lexical_binding | SAME_ERROR_CODE | (1054, "Unknown column 'missing' in 'WHERE'");  | (1054, "campo nao encontrado: 'missing'");  |
| trailing_comma | lexical_binding | SAME_ERROR_CODE | (1064, "You have an error in your SQL syntax; check the manual that corresponds to your MariaDB server version for the right syntax to use near 'FROM ca_a' at line 1");  | (1064, "expressao esperada: 'FROM'");  |
| projection_star | queries | MATCH | [[['number', '1'], ['number', '1'], ['text', ''], ['number', '0.1'], ['number', '2']], [['number', '2'], None, None, ['number', '0.2'], None], [['number', '3'], ['number', '2'], ['text', 'ação'], ['number', '0.3'], ['num | [[['number', '1'], ['number', '1'], ['text', ''], ['number', '0.1'], ['number', '2']], [['number', '2'], None, None, ['number', '0.2'], None], [['number', '3'], ['number', '2'], ['text', 'ação'], ['number', '0.3'], ['num |
| distinct_star | queries | MATCH | [[['number', '1'], ['number', '1'], ['text', ''], ['number', '0.1']], [['number', '2'], None, None, ['number', '0.2']], [['number', '3'], ['number', '2'], ['text', 'ação'], ['number', '0.3']], [['number', '4'], ['number' | [[['number', '1'], ['number', '1'], ['text', ''], ['number', '0.1']], [['number', '2'], None, None, ['number', '0.2']], [['number', '3'], ['number', '2'], ['text', 'ação'], ['number', '0.3']], [['number', '4'], ['number' |
| null_index | queries | MATCH | [[['number', '2']], [['number', '5']]] | [[['number', '2']], [['number', '5']]] |
| not_between_index | queries | MATCH | [[['number', '3']]] | [[['number', '3']]] |
| or_index | queries | MATCH | [[['number', '1']], [['number', '2']], [['number', '4']], [['number', '5']]] | [[['number', '1']], [['number', '2']], [['number', '4']], [['number', '5']]] |
| self_join | queries | MATCH | [[['number', '1'], ['number', '1']], [['number', '1'], ['number', '4']], [['number', '2'], ['number', '3']]] | [[['number', '1'], ['number', '1']], [['number', '1'], ['number', '4']], [['number', '2'], ['number', '3']]] |
| left_join_null | queries | MATCH | [[['number', '2'], None], [['number', '4'], None], [['number', '5'], None]] | [[['number', '2'], None], [['number', '4'], None], [['number', '5'], None]] |
| right_join | queries | MATCH | [[['number', '1'], ['number', '1']], [['number', '1'], ['number', '2']], [['number', '3'], ['number', '3']], [None, ['number', '4']], [None, ['number', '5']]] | [[['number', '1'], ['number', '1']], [['number', '1'], ['number', '2']], [['number', '3'], ['number', '3']], [None, ['number', '4']], [None, ['number', '5']]] |
| full_join | queries | SAME_ERROR_CODE | (1064, "You have an error in your SQL syntax; check the manual that corresponds to your MariaDB server version for the right syntax to use near 'FULL OUTER JOIN ca_b b ON b.aid=a.id ORDER BY a.id,b.bid' at line 1");  | (1064, 'FULL JOIN is not supported by this MySQL dialect');  |
| using_join | queries | MATCH | [[['number', '1']], [['number', '3']]] | [[['number', '1']], [['number', '3']]] |
| natural_join | queries | MATCH | [[['number', '1']], [['number', '3']]] | [[['number', '1']], [['number', '3']]] |
| correlated_exists | queries | MATCH | [[['number', '1']], [['number', '2']]] | [[['number', '1']], [['number', '2']]] |
| correlated_in | queries | MATCH | [[['number', '1']], [['number', '2']]] | [[['number', '1']], [['number', '2']]] |
| scalar_many_rows | queries | ERROR_CODE | (1242, 'Subquery returns more than 1 row');  | (1064, 'subconsulta escalar deve retornar uma coluna e no maximo uma linha');  |
| scalar_no_rows | queries | MATCH | [[None]] | [[None]] |
| derived_table | queries | MATCH | [[['number', '2']], [['number', '5']]] | [[['number', '2']], [['number', '5']]] |
| cte | queries | MATCH | [[['number', '2']], [['number', '5']]] | [[['number', '2']], [['number', '5']]] |
| recursive_cte | queries | MATCH | [[['number', '1']], [['number', '2']], [['number', '3']]] | [[['number', '1']], [['number', '2']], [['number', '3']]] |
| window | queries | MATCH | [[['number', '1'], ['number', '1']], [['number', '2'], ['number', '2']], [['number', '3'], ['number', '3']], [['number', '4'], ['number', '4']], [['number', '5'], ['number', '5']]] | [[['number', '1'], ['number', '1']], [['number', '2'], ['number', '2']], [['number', '3'], ['number', '3']], [['number', '4'], ['number', '4']], [['number', '5'], ['number', '5']]] |
| window_partition | queries | MATCH | [[['number', '1'], ['number', '1']], [['number', '2'], ['number', '2']], [['number', '3'], ['number', '3']], [['number', '4'], ['number', '5']], [['number', '5'], ['number', '7']]] | [[['number', '1'], ['number', '1']], [['number', '2'], ['number', '2']], [['number', '3'], ['number', '3']], [['number', '4'], ['number', '5']], [['number', '5'], ['number', '7']]] |
| window_peers | queries | MATCH | [[['number', '1'], ['number', '12']], [['number', '2'], ['number', '7']], [['number', '3'], ['number', '15']], [['number', '4'], ['number', '12']], [['number', '5'], ['number', '7']]] | [[['number', '1'], ['number', '12']], [['number', '2'], ['number', '7']], [['number', '3'], ['number', '15']], [['number', '4'], ['number', '12']], [['number', '5'], ['number', '7']]] |
| window_rows | queries | MATCH | [[['number', '1'], ['number', '8']], [['number', '2'], ['number', '2']], [['number', '3'], ['number', '15']], [['number', '4'], ['number', '12']], [['number', '5'], ['number', '7']]] | [[['number', '1'], ['number', '8']], [['number', '2'], ['number', '2']], [['number', '3'], ['number', '15']], [['number', '4'], ['number', '12']], [['number', '5'], ['number', '7']]] |
| window_full | queries | MATCH | [[['number', '1'], ['number', '5']], [['number', '2'], ['number', '7']], [['number', '3'], ['number', '3']], [['number', '4'], ['number', '5']], [['number', '5'], ['number', '7']]] | [[['number', '1'], ['number', '5']], [['number', '2'], ['number', '7']], [['number', '3'], ['number', '3']], [['number', '4'], ['number', '5']], [['number', '5'], ['number', '7']]] |
| window_counts | queries | MATCH | [[['number', '1'], ['number', '3'], ['number', '5']], [['number', '2'], ['number', '3'], ['number', '5']], [['number', '3'], ['number', '3'], ['number', '5']], [['number', '4'], ['number', '3'], ['number', '5']], [['numb | [[['number', '1'], ['number', '3'], ['number', '5']], [['number', '2'], ['number', '3'], ['number', '5']], [['number', '3'], ['number', '3'], ['number', '5']], [['number', '4'], ['number', '3'], ['number', '5']], [['numb |
| window_ranks | queries | MATCH | [[['number', '1'], ['number', '3'], ['number', '2']], [['number', '2'], ['number', '1'], ['number', '1']], [['number', '3'], ['number', '5'], ['number', '3']], [['number', '4'], ['number', '3'], ['number', '2']], [['numb | [[['number', '1'], ['number', '3'], ['number', '2']], [['number', '2'], ['number', '1'], ['number', '1']], [['number', '3'], ['number', '5'], ['number', '3']], [['number', '4'], ['number', '3'], ['number', '2']], [['numb |
| window_multiple | queries | MATCH | [[['number', '1'], ['number', '1'], ['number', '5']], [['number', '2'], ['number', '2'], ['number', '4']], [['number', '3'], ['number', '3'], ['number', '3']], [['number', '4'], ['number', '4'], ['number', '2']], [['numb | [[['number', '1'], ['number', '1'], ['number', '5']], [['number', '2'], ['number', '2'], ['number', '4']], [['number', '3'], ['number', '3'], ['number', '3']], [['number', '4'], ['number', '4'], ['number', '2']], [['numb |
| window_limit | queries | MATCH | [[['number', '3'], ['number', '14']], [['number', '4'], ['number', '14']]] | [[['number', '3'], ['number', '14']], [['number', '4'], ['number', '14']]] |
| window_empty | queries | MATCH | [] | [] |
| window_union | queries | MATCH | [[['number', '1']], [['number', '2']], [['number', '9']]] | [[['number', '1']], [['number', '2']], [['number', '9']]] |
| window_union_reverse | queries | MATCH | [[['number', '1']], [['number', '2']], [['number', '9']]] | [[['number', '1']], [['number', '2']], [['number', '9']]] |
| window_union_distinct | queries | MATCH | [[['number', '1']], [['number', '2']]] | [[['number', '1']], [['number', '2']]] |
| window_union_limit | queries | MATCH | [[['number', '2']]] | [[['number', '2']]] |
| window_union_chain | queries | MATCH | [[['number', '1']]] | [[['number', '1']]] |
| window_union_empty_type | queries | MATCH | [[['number', '9']]] | [[['number', '9']]] |
| window_lag_lead | queries | MATCH | [[['number', '1'], None, None], [['number', '2'], ['number', '1'], ['number', '2']], [['number', '3'], None, ['number', '1']], [['number', '4'], ['number', '2'], None], [['number', '5'], ['number', '1'], None]] | [[['number', '1'], None, None], [['number', '2'], ['number', '1'], ['number', '2']], [['number', '3'], None, ['number', '1']], [['number', '4'], ['number', '2'], None], [['number', '5'], ['number', '1'], None]] |
| window_lag_partition | queries | MATCH | [[['number', '1'], None], [['number', '2'], None], [['number', '3'], None], [['number', '4'], ['number', '1']], [['number', '5'], ['number', '2']]] | [[['number', '1'], None], [['number', '2'], None], [['number', '3'], None], [['number', '4'], ['number', '1']], [['number', '5'], ['number', '2']]] |
| window_lag_offset | queries | MATCH | [[['number', '1'], None, None], [['number', '2'], None, ['number', '1']], [['number', '3'], ['number', '1'], ['number', '2']], [['number', '4'], ['number', '2'], ['number', '3']], [['number', '5'], ['number', '3'], ['num | [[['number', '1'], None, None], [['number', '2'], None, ['number', '1']], [['number', '3'], ['number', '1'], ['number', '2']], [['number', '4'], ['number', '2'], ['number', '3']], [['number', '5'], ['number', '3'], ['num |
| window_lag_zero | queries | MATCH | [[['number', '1'], ['number', '1']], [['number', '2'], ['number', '2']], [['number', '3'], ['number', '3']], [['number', '4'], ['number', '4']], [['number', '5'], ['number', '5']]] | [[['number', '1'], ['number', '1']], [['number', '2'], ['number', '2']], [['number', '3'], ['number', '3']], [['number', '4'], ['number', '4']], [['number', '5'], ['number', '5']]] |
| window_lag_null_offset | queries | MATCH | [[['number', '1'], ['number', '1']], [['number', '2'], ['number', '2']], [['number', '3'], ['number', '3']], [['number', '4'], ['number', '4']], [['number', '5'], ['number', '5']]] | [[['number', '1'], ['number', '1']], [['number', '2'], ['number', '2']], [['number', '3'], ['number', '3']], [['number', '4'], ['number', '4']], [['number', '5'], ['number', '5']]] |
| union_all | queries | MATCH | [[['number', '1']], [['number', '1']], [['number', '2']], [['number', '2']]] | [[['number', '1']], [['number', '1']], [['number', '2']], [['number', '2']]] |
| intersect | queries | MATCH | [[['number', '1']], [['number', '3']]] | [[['number', '1']], [['number', '3']]] |
| except | queries | MATCH | [[['number', '2']], [['number', '4']], [['number', '5']]] | [[['number', '2']], [['number', '4']], [['number', '5']]] |
| group_null | queries | MATCH | [[None, ['number', '2']], [['number', '1'], ['number', '2']], [['number', '2'], ['number', '1']]] | [[None, ['number', '2']], [['number', '1'], ['number', '2']], [['number', '2'], ['number', '1']]] |
| group_expr | queries | MATCH | [[['number', '0'], ['number', '2']], [['number', '1'], ['number', '2']], [['number', '2'], ['number', '1']]] | [[['number', '0'], ['number', '2']], [['number', '1'], ['number', '2']], [['number', '2'], ['number', '1']]] |
| having_expr | queries | MATCH | [[None, ['number', '7']], [['number', '1'], ['number', '5']]] | [[None, ['number', '7']], [['number', '1'], ['number', '5']]] |
| empty_aggregate | queries | MATCH | [[['number', '0'], None, None, None, None]] | [[['number', '0'], None, None, None, None]] |
| count_distinct | queries | MATCH | [[['number', '2']]] | [[['number', '2']]] |
| invalid_group | queries | MATCH | [[['number', '2'], None], [['number', '1'], ['number', '1']], [['number', '3'], ['number', '2']]] | [[['number', '2'], None], [['number', '1'], ['number', '1']], [['number', '3'], ['number', '2']]] |
| row_constructor | queries | MATCH | [[['number', '1']], [['number', '3']]] | [[['number', '1']], [['number', '3']]] |
| order_9 | queries | MATCH | [[['number', '1']], [['number', '2']], [['number', '3']], [['number', '4']], [['number', '5']]] | [[['number', '1']], [['number', '2']], [['number', '3']], [['number', '4']], [['number', '5']]] |
| coalesce_9 | queries | MATCH | [[['number', '9']]] | [[['number', '9']]] |
| large_text_expression | queries | MATCH | [[['number', '301']]] | [[['number', '301']]] |
| update_expression | dml | MATCH | [[['number', '1'], ['number', '11'], ['text', 'a']], [['number', '2'], ['number', '20'], ['text', 'b']]] | [[['number', '1'], ['number', '11'], ['text', 'a']], [['number', '2'], ['number', '20'], ['text', 'b']]] |
| delete_predicate | dml | MATCH | [[['number', '1'], ['number', '10'], ['text', 'a']], [['number', '2'], ['number', '20'], ['text', 'b']]] | [[['number', '1'], ['number', '10'], ['text', 'a']], [['number', '2'], ['number', '20'], ['text', 'b']]] |
| insert_select | dml | MATCH | [[['number', '1'], ['number', '10'], ['text', 'a']], [['number', '2'], ['number', '20'], ['text', 'b']], [['number', '11'], ['number', '110'], ['text', 'a']], [['number', '12'], ['number', '120'], ['text', 'b']]] | [[['number', '1'], ['number', '10'], ['text', 'a']], [['number', '2'], ['number', '20'], ['text', 'b']], [['number', '11'], ['number', '110'], ['text', 'a']], [['number', '12'], ['number', '120'], ['text', 'b']]] |
| update_null | dml | MATCH | [[['number', '1'], ['number', '10'], None], [['number', '2'], ['number', '20'], ['text', 'b']]] | [[['number', '1'], ['number', '10'], None], [['number', '2'], ['number', '20'], ['text', 'b']]] |
| insert_returning | dml | MATCH | [[['number', '3'], ['number', '30']]] | [[['number', '3'], ['number', '30']]] |
| check_constraint | dml | ERROR_CODE | (4025, 'CONSTRAINT `ca_mut.id` failed for `sql_audit_spec_f573557da758_102`.`ca_mut`');  | (3819, "CHECK constraint 'ca_mut_check1' on table 'ca_mut' is violated");  |
| not_null | dml | SAME_ERROR_CODE | (1048, "Column 'id' cannot be null");  | (1048, "null value in column 'id' violates not-null constraint");  |
| rollback | transaction | MATCH | [[['number', '1'], ['number', '10'], ['text', 'a']], [['number', '2'], ['number', '20'], ['text', 'b']]] | [[['number', '1'], ['number', '10'], ['text', 'a']], [['number', '2'], ['number', '20'], ['text', 'b']]] |
| savepoint | transaction | MATCH | [[['number', '1'], ['number', '10'], ['text', 'a']], [['number', '2'], ['number', '20'], ['text', 'b']]] | [[['number', '1'], ['number', '10'], ['text', 'a']], [['number', '2'], ['number', '20'], ['text', 'b']]] |
| hash_comment | mysql | MATCH | [[['number', '7']]] | [[['number', '7']]] |
| quoted_identifier_escape | mysql | MATCH | [[['number', '1']]] | [[['number', '1']]] |
| null_safe_equal | mysql | MATCH | [[['number', '1']]] | [[['number', '1']]] |
| xor | mysql | MATCH | [[['number', '1']]] | [[['number', '1']]] |
| binary_compare | mysql | MATCH | [[['number', '0']]] | [[['number', '0']]] |
| double_quote_string | mysql | MATCH | [[['text', 'abc']]] | [[['text', 'abc']]] |
| unsigned_cast | mysql | WARNINGS | [[['number', '18446744073709551615']]] | [[['number', '18446744073709551615']]] |
| json_extract | mysql | MATCH | [[['text', '1']]] | [[['text', '1']]] |
| ansi_quotes | session | MATCH | [[['number', '1']]] | [[['number', '1']]] |
| pipes_as_concat | session | MATCH | [[['text', 'ab']]] | [[['text', 'ab']]] |
| prepare_execute | prepare | MATCH | [[['number', '2']]] | [[['number', '2']]] |
| prepare_missing_column | prepare | SAME_ERROR_CODE | (1054, "Unknown column 'missing' in 'SELECT'");  | (1054, "campo nao encontrado: 'ca_a.missing'");  |
| duplicate_key | dml | MATCH | [[['number', '1'], ['number', '10'], ['text', 'c']], [['number', '2'], ['number', '20'], ['text', 'b']]] | [[['number', '1'], ['number', '10'], ['text', 'c']], [['number', '2'], ['number', '20'], ['text', 'b']]] |
| natural_star | resources | MATCH | [[['number', '1'], ['number', '1'], ['text', ''], ['number', '0.1']], [['number', '3'], ['number', '2'], ['text', 'ação'], ['number', '0.3']]] | [[['number', '1'], ['number', '1'], ['text', ''], ['number', '0.1']], [['number', '3'], ['number', '2'], ['text', 'ação'], ['number', '0.3']]] |
| natural_right_star | resources | MATCH | [[['number', '1'], ['number', '1'], ['text', ''], ['number', '0.1']], [['number', '2'], None, None, ['number', '0.2']], [['number', '3'], ['number', '2'], ['text', 'ação'], ['number', '0.3']], [['number', '4'], ['number' | [[['number', '1'], ['number', '1'], ['text', ''], ['number', '0.1']], [['number', '2'], None, None, ['number', '0.2']], [['number', '3'], ['number', '2'], ['text', 'ação'], ['number', '0.3']], [['number', '4'], ['number' |
| using_star | resources | MATCH | [[['number', '1'], ['number', '1'], ['text', ''], ['number', '0.1']], [['number', '3'], ['number', '2'], ['text', 'ação'], ['number', '0.3']]] | [[['number', '1'], ['number', '1'], ['text', ''], ['number', '0.1']], [['number', '3'], ['number', '2'], ['text', 'ação'], ['number', '0.3']]] |
| join_star_columns | resources | MATCH | [[['number', '1'], ['number', '1'], ['text', ''], ['number', '0.1'], ['number', '1'], ['number', '1']], [['number', '1'], ['number', '1'], ['text', ''], ['number', '0.1'], ['number', '2'], ['number', '1']], [['number', ' | [[['number', '1'], ['number', '1'], ['text', ''], ['number', '0.1'], ['number', '1'], ['number', '1']], [['number', '1'], ['number', '1'], ['text', ''], ['number', '0.1'], ['number', '2'], ['number', '1']], [['number', ' |
| natural_on_invalid | resources | SAME_ERROR_CODE | (1064, "You have an error in your SQL syntax; check the manual that corresponds to your MariaDB server version for the right syntax to use near 'ON ca_a.id=ca_c.id' at line 1");  | (1064, 'NATURAL JOIN cannot have ON or USING');  |
| join_ambiguous | resources | ERROR_CODE | (1052, "Column 'id' in SELECT is ambiguous");  | (1054, "campo nao encontrado: 'ca_a.id'");  |
| row_in_subquery | resources | MATCH | [[['number', '1']], [['number', '3']], [['number', '4']]] | [[['number', '1']], [['number', '3']], [['number', '4']]] |
| row_correlated | resources | MATCH | [[['number', '1']], [['number', '3']], [['number', '4']]] | [[['number', '1']], [['number', '3']], [['number', '4']]] |
| row_null_equal | resources | MATCH | [[None]] | [[None]] |
| row_null_unequal | resources | MATCH | [[['number', '0']]] | [[['number', '0']]] |
| row_null_order | resources | MATCH | [[['number', '1']]] | [[['number', '1']]] |
| row_arity | resources | ERROR_CODE | (1241, 'Operand should contain 2 column(s)');  | (1064, 'row expressions must have the same number of fields');  |
| in_empty_null | resources | MATCH | [[['number', '0']]] | [[['number', '0']]] |
| fetch_ties | resources | MATCH | [[['number', '2']], [['number', '5']]] | [[['number', '2']], [['number', '5']]] |
| fetch_ties_offset | resources | MATCH | [[['number', '5']]] | [[['number', '5']]] |
| fetch_ties_alias | resources | MATCH | [[None], [None]] | [[None], [None]] |
| fetch_ties_union | resources | MATCH | [[None], [None]] | [[None], [None]] |
| fetch_ties_missing_order | resources | ERROR_CODE | (4180, 'FETCH ... WITH TIES requires ORDER BY clause to be present');  | (1064, 'FETCH WITH TIES requires ORDER BY');  |
| window_rows_offset | resources | MATCH | [[['number', '1'], ['number', '1']], [['number', '2'], ['number', '3']], [['number', '3'], ['number', '3']], [['number', '4'], ['number', '3']], [['number', '5'], ['number', '1']]] | [[['number', '1'], ['number', '1']], [['number', '2'], ['number', '3']], [['number', '3'], ['number', '3']], [['number', '4'], ['number', '3']], [['number', '5'], ['number', '1']]] |
| window_range_offset | resources | MATCH | [[['number', '1'], ['number', '1']], [['number', '2'], ['number', '1']], [['number', '3'], ['number', '2']], [['number', '4'], ['number', '3']], [['number', '5'], ['number', '1']]] | [[['number', '1'], ['number', '1']], [['number', '2'], ['number', '1']], [['number', '3'], ['number', '2']], [['number', '4'], ['number', '3']], [['number', '5'], ['number', '1']]] |
| window_range_fraction | resources | MATCH | [[['number', '1'], ['number', '1']], [['number', '2'], ['number', '1']], [['number', '3'], ['number', '2']], [['number', '4'], ['number', '3']], [['number', '5'], ['number', '1']]] | [[['number', '1'], ['number', '1']], [['number', '2'], ['number', '1']], [['number', '3'], ['number', '2']], [['number', '4'], ['number', '3']], [['number', '5'], ['number', '1']]] |
| window_range_fraction_integer | resources | MATCH | [[['number', '1'], ['number', '1']], [['number', '2'], None], [['number', '3'], ['number', '2']], [['number', '4'], ['number', '1']], [['number', '5'], None]] | [[['number', '1'], ['number', '1']], [['number', '2'], None], [['number', '3'], ['number', '2']], [['number', '4'], ['number', '1']], [['number', '5'], None]] |
| window_named | resources | MATCH | [[['number', '1'], ['number', '2']], [['number', '2'], None], [['number', '3'], ['number', '2']], [['number', '4'], ['number', '2']], [['number', '5'], None]] | [[['number', '1'], ['number', '2']], [['number', '2'], None], [['number', '3'], ['number', '2']], [['number', '4'], ['number', '2']], [['number', '5'], None]] |
| window_named_inherit | resources | MATCH | [[['number', '1'], ['number', '1']], [['number', '2'], ['number', '1']], [['number', '3'], ['number', '2']], [['number', '4'], ['number', '3']], [['number', '5'], ['number', '1']]] | [[['number', '1'], ['number', '1']], [['number', '2'], ['number', '1']], [['number', '3'], ['number', '2']], [['number', '4'], ['number', '3']], [['number', '5'], ['number', '1']]] |
| window_expr_add | resources | MATCH | [[['number', '1'], ['number', '2']], [['number', '2'], ['number', '3']], [['number', '3'], ['number', '4']], [['number', '4'], ['number', '5']], [['number', '5'], ['number', '6']]] | [[['number', '1'], ['number', '2']], [['number', '2'], ['number', '3']], [['number', '3'], ['number', '4']], [['number', '4'], ['number', '5']], [['number', '5'], ['number', '6']]] |
| window_expr_coalesce | resources | MATCH | [[['number', '1'], ['number', '99']], [['number', '2'], ['number', '1']], [['number', '3'], ['number', '99']], [['number', '4'], ['number', '2']], [['number', '5'], ['number', '1']]] | [[['number', '1'], ['number', '99']], [['number', '2'], ['number', '1']], [['number', '3'], ['number', '99']], [['number', '4'], ['number', '2']], [['number', '5'], ['number', '1']]] |
| window_expr_columns | resources | MATCH | [[['number', '5']], [['number', '6']], [['number', '7']], [['number', '8']], [['number', '9']]] | [[['number', '5']], [['number', '6']], [['number', '7']], [['number', '8']], [['number', '9']]] |
| window_expr_multiple | resources | MATCH | [[['number', '6']], [['number', '6']], [['number', '6']], [['number', '6']], [['number', '6']]] | [[['number', '6']], [['number', '6']], [['number', '6']], [['number', '6']], [['number', '6']]] |
| window_expr_aggregate | resources | MATCH | [[None, None], [['number', '1'], ['number', '6']], [['number', '2'], ['number', '6']]] | [[None, None], [['number', '1'], ['number', '6']], [['number', '2'], ['number', '6']]] |
| window_star | resources | MATCH | [[['number', '1'], ['number', '1'], ['text', ''], ['number', '0.1'], ['number', '1']], [['number', '2'], None, None, ['number', '0.2'], ['number', '2']], [['number', '3'], ['number', '2'], ['text', 'ação'], ['number', '0 | [[['number', '1'], ['number', '1'], ['text', ''], ['number', '0.1'], ['number', '1']], [['number', '2'], None, None, ['number', '0.2'], ['number', '2']], [['number', '3'], ['number', '2'], ['text', 'ação'], ['number', '0 |
| window_distinct | resources | MATCH | [[None], [['number', '2']]] | [[None], [['number', '2']]] |
| window_intersect | resources | MATCH | [[['number', '2']]] | [[['number', '2']]] |
| window_except | resources | MATCH | [[['number', '1']], [['number', '3']], [['number', '4']], [['number', '5']]] | [[['number', '1']], [['number', '3']], [['number', '4']], [['number', '5']]] |
| set_precedence | resources | MATCH | [[['number', '1']], [['number', '2']]] | [[['number', '1']], [['number', '2']]] |
| set_local_limits | resources | MATCH | [[['number', '1']], [['number', '5']]] | [[['number', '1']], [['number', '5']]] |
| set_intersect_all | resources | MATCH | [[None], [['number', '1']]] | [[None], [['number', '1']]] |
| set_except_all | resources | MATCH | [[None], [None], [['number', '1']], [['number', '2']]] | [[None], [None], [['number', '1']], [['number', '2']]] |
| set_null_type | resources | MATCH | [[None], [['number', '1']]] | [[None], [['number', '1']]] |
| set_unknown_type | resources | MATCH | [[['text', '1']], [['text', '2']]] | [[['text', '1']], [['text', '2']]] |
| set_unknown_invalid | resources | MATCH | [[['text', '1']], [['text', 'invalid']]] | [[['text', '1']], [['text', 'invalid']]] |
| json_multi_paths | resources | MATCH | [[['text', '[1, 2]']]] | [[['text', '[1, 2]']]] |
| mode_restore | resources | MATCH | [[['number', '1']]] | [[['number', '1']]] |
| mode_compound | resources | MATCH | [[['number', '1']]] | [[['number', '1']]] |
| mode_restore_compound | resources | MATCH | [[['text', 'ANSI_QUOTES']]] | [[['text', 'ANSI_QUOTES']]] |
| mode_strict_division | resources | ERROR_CODE | (1365, 'Division by 0');  | (1064, 'valor literal esperado no INSERT');  |
| check_null | resources | MATCH | [[None], [['number', '1']]] | [[None], [['number', '1']]] |
| cte_recursive_alias | resources | MATCH | [[['number', '15']]] | [[['number', '15']]] |
| cte_recursive_distinct | resources | MATCH | [[['number', '1']]] | [[['number', '1']]] |
| cte_multiple_join | resources | MATCH | [[['number', '2'], ['number', '3']]] | [[['number', '2'], ['number', '3']]] |
| cte_long_text | resources | MATCH | [[['number', '600']]] | [[['number', '600']]] |
| cte_empty | resources | MATCH | [] | [] |
| cte_repeated_reference | resources | MATCH | [[['number', '1'], ['number', '1']], [['number', '2'], ['number', '2']], [['number', '3'], ['number', '3']], [['number', '4'], ['number', '4']], [['number', '5'], ['number', '5']]] | [[['number', '1'], ['number', '1']], [['number', '2'], ['number', '2']], [['number', '3'], ['number', '3']], [['number', '4'], ['number', '4']], [['number', '5'], ['number', '5']]] |
| cte_recursive_depth | resources | MATCH | [[['number', '50'], ['number', '50']]] | [[['number', '50'], ['number', '50']]] |
| check_update | resources | ERROR_CODE | (4025, 'CONSTRAINT `ca_mut.n` failed for `sql_audit_spec_f573557da758_172`.`ca_mut`');  | (3819, "CHECK constraint 'ca_mut_check1' on table 'ca_mut' is violated");  |
| check_alter_existing | resources | ERROR_CODE | (4025, 'CONSTRAINT `positive_n` failed for `sql_audit_spec_f573557da758_173`.`ca_mut`');  | (3819, "CHECK constraint 'positive_n' on table 'ca_mut' is violated");  |
| check_catalog_count | check_catalog | DATA | [[['number', '2']]] | [[['number', '1']]] |
| check_catalog_projection | check_catalog | MATCH | [[['text', 'audit_positive']]] | [[['text', 'audit_positive']]] |
| check_catalog_expression | check_catalog | DATA | [[['number', '2']]] | [[['number', '1']]] |
| savepoint_restore | resources | MATCH | [[['number', '1'], ['number', '10']]] | [[['number', '1'], ['number', '10']]] |
| name_ascii_31 | identifiers | MATCH | [[['number', '7']]] | [[['number', '7']]] |
| name_ascii_32 | identifiers | MATCH | [[['number', '7']]] | [[['number', '7']]] |
| name_ascii_63 | identifiers | MATCH | [[['number', '7']]] | [[['number', '7']]] |
| name_ascii_64 | identifiers | MATCH | [[['number', '7']]] | [[['number', '7']]] |
| name_ascii_65 | identifiers | SAME_ERROR_CODE | (1059, "Identifier name 'ttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttttt' is too long");  | (1059, 'identificador excede 64 bytes');  |
| name_unicode_32 | identifiers | MATCH | [[['number', '7']]] | [[['number', '7']]] |
| name_unicode_33 | identifiers | SETUP_GAP | [[['number', '7']]] | (1059, 'identificador excede 64 bytes');  |
| name_unicode_64 | identifiers | SETUP_GAP | [[['number', '7']]] | (1059, 'identificador excede 64 bytes');  |
| alias_64 | identifiers | MATCH | [[['number', '1']]] | [[['number', '1']]] |
| alias_65 | identifiers | REJECTS_VALID | [[['number', '1']]] | (1059, 'identificador excede 64 bytes');  |
| alias_256 | identifiers | REJECTS_VALID | [[['number', '1']]] | (1059, 'identificador excede 64 bytes');  |
| alias_257 | identifiers | REJECTS_VALID | [[['number', '1']]] | (1059, 'identificador excede 64 bytes');  |
| trailing_space_name | identifiers | ACCEPTS_REFERENCE_REJECTED | (1166, "Incorrect column name 'bad '");  | [] |
| escaped_backtick | identifiers | MATCH | [[['number', '7']]] | [[['number', '7']]] |
| decimal65 | types | SETUP_GAP | [[['number', '1234567890123456789012345678901234567890']]] | (1064, 'DECIMAL(65,0) excede o limite exato de 38 digitos');  |
| decimal_scale | types | MATCH | [[['number', '1.1234567891']]] | [[['number', '1.1234567891']]] |
| unsigned64 | types | MATCH | [[['number', '18446744073709551615']]] | [[['number', '18446744073709551615']]] |
| signed64 | types | MATCH | [[['number', '9223372036854775807']]] | [[['number', '9223372036854775807']]] |
| varchar_utf8 | types | CLIENT_ERROR | [[['text', 'ação']]] | 'utf-8' codec can't decode byte 0xc3 in position 3: unexpected end of data;  |
| char_spaces | types | METADATA | [[['text', 'a']]] | [[['text', 'a']]] |
| datetime6 | types | DATA | [[['date', '2024-02-29 12:34:56.123456']]] | [[['date', '2024-02-29 12:34:56']]] |
| time_negative | types | DATA | [[['date', '-2 days, 22:58:58']]] | [[['number', '4294967271']]] |
| enum | types | METADATA | [[['text', 'b']]] | [[['text', 'b']]] |
| json | types | METADATA | [[['text', '{"a":1}']]] | [[['text', '{"a":1}']]] |
| tiny_overflow_strict | validation | ACCEPTS_REFERENCE_REJECTED | (1264, "Out of range value for column 'v' at row 1"); [] | [[['number', '-128']]] |
| tiny_overflow_permissive | validation | DATA | [[['number', '127']]] | [[['number', '-128']]] |
| unsigned_negative_strict | validation | ACCEPTS_REFERENCE_REJECTED | (1264, "Out of range value for column 'v' at row 1"); [] | [[['number', '4294967295']]] |
| unsigned_negative_permissive | validation | DATA | [[['number', '0']]] | [[['number', '4294967295']]] |
| decimal_overflow_strict | validation | ACCEPTS_REFERENCE_REJECTED | (1264, "Out of range value for column 'v' at row 1"); [] | [[['number', '123.4']]] |
| decimal_overflow_permissive | validation | DATA | [[['number', '99.9']]] | [[['number', '123.4']]] |
| varchar_overflow_strict | validation | ACCEPTS_REFERENCE_REJECTED | (1406, "Data too long for column 'v' at row 1"); [] | [[['text', 'abc']]] |
| varchar_overflow_permissive | validation | WARNINGS | [[['text', 'abc']]] | [[['text', 'abc']]] |
| invalid_integer_strict | validation | ACCEPTS_REFERENCE_REJECTED | (1366, "Incorrect integer value: 'abc' for column `sql_audit_spec_f573557da758_210`.`spec_t`.`v` at row 1"); [] | [[['number', '0']]] |
| invalid_integer_permissive | validation | WARNINGS | [[['number', '0']]] | [[['number', '0']]] |
| invalid_date_strict | validation | ERROR_CODE | (1292, "Incorrect date value: '2024-02-30' for column `sql_audit_spec_f573557da758_212`.`spec_t`.`v` at row 1"); [] | (1064, "valor de data invalido para a coluna 'v': '2024-02-30'"); [] |
| invalid_date_permissive | validation | REJECTS_VALID | [[['text', '0000-00-00']]] | (1064, "valor de data invalido para a coluna 'v': '2024-02-30'"); [] |
| invalid_json_strict | validation | ERROR_CODE | (4025, 'CONSTRAINT `spec_t.v` failed for `sql_audit_spec_f573557da758_214`.`spec_t`'); [] | (1064, "sintaxe de JSON invalida para a coluna 'v': '{bad}'"); [] |
| invalid_json_permissive | validation | ERROR_CODE | (4025, 'CONSTRAINT `spec_t.v` failed for `sql_audit_spec_f573557da758_215`.`spec_t`'); [] | (1064, "sintaxe de JSON invalida para a coluna 'v': '{bad}'"); [] |
| null_multi_strict | null_default | SAME_ERROR_CODE | (1048, "Column 'n' cannot be null"); [] | (1048, "null value in column 'n' violates not-null constraint"); [] |
| null_multi_permissive | null_default | WARNINGS | [[['number', '1'], ['number', '1']], [['number', '2'], ['number', '0']]] | [[['number', '1'], ['number', '1']], [['number', '2'], ['number', '0']]] |
| default_omitted | null_default | MATCH | [[['number', '1'], ['number', '9']]] | [[['number', '1'], ['number', '9']]] |
| unique_null | null_default | MATCH | [[None], [None], [['number', '1']]] | [[None], [None], [['number', '1']]] |
| unique5 | constraints | SETUP_GAP | (1062, "Duplicate entry '1-2-3-4-5' for key 'five'");  | (1064, 'indice excede 4 campos do catalogo');  |
| fk_restrict | constraints | SETUP_GAP | (1451, 'Cannot delete or update a parent row: a foreign key constraint fails (`sql_audit_spec_f573557da758_221`.`spec_child`, CONSTRAINT `spec_child_ibfk_1` FOREIGN KEY (`pid`) REFERENCES `spec_parent` (`id`))'); [[['num | (1064, 'coluna esperada no CREATE TABLE');  |
| fk_named_restrict | constraints | ERROR_CODE | (1451, 'Cannot delete or update a parent row: a foreign key constraint fails (`sql_audit_spec_f573557da758_222`.`spec_child`, CONSTRAINT `spec_fk` FOREIGN KEY (`pid`) REFERENCES `spec_parent` (`id`))'); [[['number', '1'] | (1064, 'Cannot delete or update a parent row: a foreign key constraint fails (`spec_child`, CONSTRAINT `spec_fk` FOREIGN KEY (`pid`) REFERENCES `spec_parent` (`id`))'); [[['number', '1'], ['number', '1']]] |
| fk_cascade | constraints | SETUP_GAP | [] | (1064, 'coluna esperada no CREATE TABLE');  |
| fk_named_cascade | constraints | MATCH | [] | [] |
| fk_set_null | constraints | SETUP_GAP | [[['number', '1'], None]] | (1064, 'coluna esperada no CREATE TABLE');  |
| fk_named_set_null | constraints | MATCH | [[['number', '1'], None]] | [[['number', '1'], None]] |
| fk_orphan | constraints | ACCEPTS_REFERENCE_REJECTED | (1452, 'Cannot add or update a child row: a foreign key constraint fails (`sql_audit_spec_f573557da758_227`.`spec_child`, CONSTRAINT `spec_child_ibfk_1` FOREIGN KEY (`pid`) REFERENCES `spec_parent` (`id`))'); [] | [[['number', '999']]] |
| fk_named | constraints | SAME_ERROR_CODE | (1452, 'Cannot add or update a child row: a foreign key constraint fails (`sql_audit_spec_f573557da758_228`.`spec_child`, CONSTRAINT `spec_fk` FOREIGN KEY (`pid`) REFERENCES `spec_parent` (`id`))'); [] | (1452, 'Cannot add or update a child row: a foreign key constraint fails (`spec_child`, CONSTRAINT `spec_fk` FOREIGN KEY (`pid`) REFERENCES `spec_parent` (`id`))'); [] |
| compare_utf8mb4_bin | collations | MATCH | [[['text', 'ABC'], ['number', '0'], ['number', '0'], ['number', '0']], [['text', 'a '], ['number', '0'], ['number', '0'], ['number', '1']], [['text', 'é'], ['number', '0'], ['number', '0'], ['number', '0']]] | [[['text', 'ABC'], ['number', '0'], ['number', '0'], ['number', '0']], [['text', 'a '], ['number', '0'], ['number', '0'], ['number', '1']], [['text', 'é'], ['number', '0'], ['number', '0'], ['number', '0']]] |
| unique_utf8mb4_bin | collations | MATCH | [] | [] |
| compare_utf8mb4_unicode_ci | collations | DATA | [[['text', 'ABC'], ['number', '1'], ['number', '0'], ['number', '0']], [['text', 'a '], ['number', '0'], ['number', '0'], ['number', '1']], [['text', 'é'], ['number', '0'], ['number', '1'], ['number', '0']]] | [[['text', 'ABC'], ['number', '0'], ['number', '0'], ['number', '0']], [['text', 'a '], ['number', '0'], ['number', '0'], ['number', '1']], [['text', 'é'], ['number', '0'], ['number', '0'], ['number', '0']]] |
| unique_utf8mb4_unicode_ci | collations | ACCEPTS_REFERENCE_REJECTED | (1062, "Duplicate entry 'abc' for key 'v'");  | [] |
| gc_order | aggregates | DATA | [[['text', 'zzzz,aaaa']]] | [[['text', 'aaaa,zzzz']]] |
| gc_limit | aggregates | DATA | [[['text', 'zzzz']]] | [[['text', 'aaaa,zzzz']]] |
| gc_max_len | aggregates | DATA | [[['text', 'zzzz']]] | [[['text', 'aaaa,zzzz']]] |
| select_limit | session | DATA | [[['number', '1']]] | [[['number', '1']], [['number', '2']], [['number', '3']], [['number', '4']], [['number', '5']]] |
| unknown_variable | session | ERROR_CODE | (1193, "Unknown system variable 'definitely_not_a_mariadb_variable'");  | (1064, "comando nao reconhecido: 'SET'");  |
| invalid_mode | session | ERROR_CODE | (1231, "Variable 'sql_mode' can't be set to the value of 'NOT_A_REAL_MODE'");  | (1064, 'unsupported or invalid sql_mode');  |
| full_group_by | session | ERROR_CODE | (1055, "'sql_audit_spec_f573557da758_239.ca_a.id' isn't in GROUP BY");  | (1064, 'column must appear in GROUP BY or an aggregate function');  |
| no_backslash | session | SETUP_GAP | [[['number', '4']]] | (1064, 'unsupported or invalid sql_mode');  |
| catalog_63 | catalog | DATA | [] | [[['text', 'spec_t']]] |
| catalog_64 | catalog | DATA | [] | [[['text', 'spec_t']]] |
| catalog_65 | catalog | MATCH | [[['text', 'spec_t']]] | [[['text', 'spec_t']]] |
| catalog_66 | catalog | DATA | [] | [[['text', 'ca_a']], [['text', 'ca_b']], [['text', 'ca_c']], [['text', 'spec_t']]] |
| column_details | catalog | DATA | [[['text', 'id'], ['text', 'NO'], ['text', 'int'], ['number', '10'], ['number', '0']], [['text', 'n'], ['text', 'YES'], ['text', 'decimal'], ['number', '12'], ['number', '3']]] | [[['text', 'id'], ['text', 'NO'], ['text', 'int'], ['text', ''], ['text', '']], [['text', 'n'], ['text', 'YES'], ['text', 'decimal'], ['text', ''], ['text', '']]] |
| prepare_limit | prepare | MATCH | [[['number', '1']], [['number', '2']]] | [[['number', '1']], [['number', '2']]] |
| prepare_catalog | prepare | SETUP_GAP | [[['text', 'ca_a']]] | (1064, "funcao desconhecida: 'DATABASE'");  |
| ddl_implicit_commit | transaction | SETUP_GAP | [[['number', '1']]] | (1064, 'nao foi possivel adicionar a coluna');  |
| statement_atomicity | transaction | SAME_ERROR_CODE | (1062, "Duplicate entry '1' for key 'PRIMARY'"); [[['number', '1']]] | (1062, "Duplicate entry for key 'id'"); [[['number', '1']]] |
| generated_column | ddl | SETUP_GAP | [[['number', '3'], ['number', '6']]] | (1064, "coluna GENERATED AS ainda nao e' suportada");  |
| alter_default | ddl | SETUP_GAP | [[['number', '9']]] | (1064, 'valor literal esperado no INSERT');  |
| view | ddl | SETUP_GAP | [[['number', '1']], [['number', '2']]] | (1064, 'TABLE esperado no DDL');  |
| varchar_utf8_bytes | types | DATA | [[['bytes', '61c3a7c3a36f']]] | [[['bytes', '61c3a7c3']]] |
| alter_default_omitted | ddl | MATCH | [[['number', '9']]] | [[['number', '9']]] |
| trigger_before | ddl | DATA | [[['number', '2']]] | [[['number', '1']]] |
| trigger_drop_table | ddl | REJECTS_VALID | [[['number', '1']]] | (1064, 'OLD/NEW ou campo invalido'); [] |
| view_create | ddl | SETUP_GAP | [[['number', '1']], [['number', '2']]] | (1064, 'esperava TABLE ou INDEX apos CREATE');  |
| stored_function | ddl | DATA | [[['number', '3']]] | [[['text', '3']]] |
| auto_zero | session | MATCH | [[['number', '0']], [['number', '1']]] | [[['number', '0']], [['number', '1']]] |
| auto_omitted | session | MATCH | [[['number', '1'], ['number', '9']]] | [[['number', '1'], ['number', '9']]] |

---

### Propriedade Intelectual e Contato

**schipmyserver** é um software proprietário desenvolvido e mantido por:

* **Autor:** Eurico Schmidt
* **Contato Comercial / Avaliação Técnica:** `euricoalvesschmidt@gmail.com`
* **Licenciamento:** Proprietário / Avaliação Técnica sob Demanda. O uso em produção, distribuição de binários ou engenharia reversa são estritamente proibidos sem contrato prévio de licença comercial.

*Copyright © 1988 Eurico Schmidt. Todos os direitos reservados.*

