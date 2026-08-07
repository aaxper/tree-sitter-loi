(definition (block) @function.inside) @function.around

(definition (variable) @parameter.inside)
(call_expression "(" (_) @parameter.inside @parameter.around . ","? @parameter.around)

(comment) @comment.inside
(comment) @comment.around
