(variable) @variable
(comment) @comment
(number) @constant.numeric
(string) @string

["for" "while"] @keyword.control.repeat
["if" "else"] @keyword.control.conditional
"return" @keyword.control.return
"include" @keyword.control.import
["continue" "break"] @keyword
["and" "or"] @keyword.operator

[
  "==" "!=" "<" ">" "<=" ">="
  "&" "|" "~" "!" ".." "+" "-" "*" "/" "%" "<<" ">>" "^"
  "->" "=>" "=" "&=" "|=" "~=" "+=" "-=" "*=" "/=" "%=" "<<=" ">>=" "^="
] @operator

["(" ")" "[" "]" "{" "}"] @punctuation.bracket
["," ":" ";" "."] @punctuation.delimiter

(call_expression . (variable) @function)

(definition . (variable) @function)
(definition . (variable) . (variable) @variable.parameter)
(definition "," . (variable) @variable.parameter)

(member_expression "." . (variable) @variable.other.member)
