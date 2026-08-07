/**
 * @file loi parser
 * @author aaxper <aaxpercious@gmail.com>
 * @license GPL
 */

/// <reference types="tree-sitter-cli/dsl" />
// @ts-check

const assign_op_table = ['->', '=>', '=', '&=', '|=', '~=', '+=', '-=', '*=', '/=', '%=', '<<=', '>>=', '^=']
const bin_op_table = [
    ['and', 'or'],
    ['==', '!='],
    ['<', '>', '<=', '>='],
    ['&', '|', '~'],
    ['..'],
    ['+', '-'],
    ['*', '/', '%'],
    ['<<', '>>'],
    ['^']
];
const prefix_op_table = ['-', '!', '~'];
const postfix_op_table = ['?', '.*']
const bin_ops = $ => choice(...bin_op_table.map((ops, i) => (ops == ['^'] ? prec.right : prec.left)(i, seq($._single_expr, choice(...ops), $._single_expr))));
const assign_ops = $ => prec.right(-1, seq($._lvalue, choice(...assign_op_table), $._expression));
const prefix_ops = $ => prec.left(15, seq(choice(...prefix_op_table), $._single_expr));
const postfix_ops = $ => prec.left(50, seq($._single_expr, choice(...postfix_op_table)));

export default grammar({
    name: "loi",

    extras: $ => [/\s/, $.comment],
    word: $ => $.variable,
    externals: $ => [$._indent, $._dedent, $._linebreak],
    conflicts: $ => [
        [$._single_lvalue, $._single_expr],
    ],

    rules: {
        source_file: $ => repeat1(choice(
            $._line,
            $.definition
        )),

        block: $ => choice(
            ';',
            seq(
                $._linebreak,
                $._indent,
                repeat1(choice(
                    $._line,
                    $.definition
                )),
                $._dedent
            )
        ),

        _line: $ => choice(
            $.for_statement,
            $.while_statement,
            $.if_statement,
            $.return_statement,
            $.continue_statement,
            $.break_statement,
            seq($.include_statement, $._linebreak),
            seq($.assignment, $._linebreak),
            seq($.call_expression, $._linebreak)
        ),

        for_statement: $ => seq('for', $.variable, ':', $._expression, $.block),
        while_statement: $ => seq('while', $._expression, $.block),
        if_statement: $ => seq(
            'if',
            $._expression,
            $.block,
            repeat(seq('else', 'if', $._expression, $.block)),
            optional(seq('else', $.block))
        ),
        return_statement: $ => seq('return', optional($._expression), $._linebreak),
        continue_statement: $ => seq('continue', $._linebreak),
        break_statement: $ => seq('break', $._linebreak),
        include_statement: $ => seq('include', choice(/\/?([\w.\-]+\/)*[\w.\-]+/, $.string)),

        definition: $ => prec(100, seq(
            choice(
                $.variable,
                seq('(', $.variable, ')')
            ),
            optional(seq(
                alias($.variable, $.parameter),
                optional('..'),
                optional(seq('=', $._single_expr)),
                repeat(prec(100, seq(
                    ',',
                    alias($.variable, $.parameter),
                    optional('..'),
                    optional(seq('=', $._single_expr))
                )))
            )),
            optional(seq(
                '|',
                choice(
                    $.include_statement,
                    $._expression
                )
            )),
            $.block
        )),

        _expression: $ => choice(
            $.list_expression,
            $.assignment,
            $._single_expr
        ),
        _single_expr: $ => choice(
            $.number,
            $.string,
            $.variable,
            $.binary_expression,
            $.prefix_expression,
            $.postfix_expression,
            $.tuple_expression,
            $.array_expression,
            $.index_expression,
            $.virtual_call_expression,
            $.member_expression,
            $.call_expression
        ),
        index_expression: $ => prec.left(20, seq(
            $._single_expr,
            '[',
            $._expression,
            ']'
        )),
        call_expression: $ => prec.left(20, seq(
            $._single_expr,
            '(',
            optional(seq(
                choice(
                    $._single_expr,
                    seq($.variable, ':', $._single_expr)
                ),
                repeat(seq(
                    ',',
                    choice(
                        $._single_expr,
                        seq($.variable, ':', $._single_expr)
                    )
                ))
            )),
            ')'
        )),
        virtual_call_expression: $ => prec.left(20, seq(
            $._single_expr,
            '{',
            optional(seq(
                choice(
                    $._single_expr,
                    seq($.variable, ':', $._single_expr)
                ),
                repeat(seq(
                    ',',
                    choice(
                        $._single_expr,
                        seq($.variable, ':', $._single_expr)
                    )
                ))
            )),
            '}'
        )),
        member_expression: $ => prec.left(50, seq(
            $._single_expr,
            '.',
            $._single_expr
        )),
        list_expression: $ => prec.left(-2, seq(
            choice($._single_expr, $.assignment),
            repeat1(seq(
                ',',
                choice($._single_expr, $.assignment)
            ))
        )),
        tuple_expression: $ => seq('(', $._expression, ')'),
        array_expression: $ => seq('[', optional($._expression), ']'),
        binary_expression: $ => bin_ops($),
        assignment: $ => assign_ops($),
        prefix_expression: $ => prefix_ops($),
        postfix_expression: $ => postfix_ops($),

        _lvalue: $ => choice(
            $._single_lvalue,
            alias($._list_lvalue, $.list_expression)
        ),
        _single_lvalue: $ => choice(
            $.variable,
            alias(
                prec.left(20, seq($._single_lvalue, '[', $._expression, ']')),
                $.index_expression
            ),
            alias(
                prec.left(50, seq($._single_lvalue, '.', $._single_expr)),
                $.member_expression
            ),
            seq('(', $._lvalue, ')')
        ),
        _list_lvalue: $ => seq(
            $._single_lvalue,
            repeat1(seq(
                ',',
                $._single_lvalue
            ))
        ),

        number: $ => /\-?\d+(\.\d+)?|\.\d+/,
        string: $ => /"([^"\\]|\\(.|\n))*"/,
        variable: $ => /[a-zA-Z_][\w_]*/,
        comment: $ => /#([^\[\n][^\n]*)?|#\[([^\]]|\]+[^\]#])*\]+#/
    }
});
