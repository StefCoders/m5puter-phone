#include "tools.h"
#include "../core/util.h"
#include <cmath>
#include <cstdlib>

// Native calculator: type an expression on the keyboard, Enter evaluates.
// Supports + - * / %, parentheses, unary minus and decimals.
namespace {
struct Eval {
    const char* p;
    bool ok = true;
    void skip() { while (*p == ' ') p++; }
    double expr() {
        double v = term();
        for (;;) { skip(); char c = *p;
            if (c == '+' || c == '-') { p++; double r = term(); v = (c == '+') ? v + r : v - r; }
            else break; }
        return v;
    }
    double term() {
        double v = unary();
        for (;;) { skip(); char c = *p;
            if (c == '*' || c == '/' || c == '%') { p++; double r = unary();
                if (c == '*') v *= r;
                else { if (r == 0) { ok = false; return 0; } v = (c == '/') ? v / r : fmod(v, r); } }
            else break; }
        return v;
    }
    double unary() { skip(); if (*p == '-') { p++; return -unary(); } if (*p == '+') { p++; return unary(); } return atom(); }
    double atom() {
        skip();
        if (*p == '(') { p++; double v = expr(); skip(); if (*p == ')') p++; else ok = false; return v; }
        char* end; double v = strtod(p, &end);
        if (end == p) { ok = false; return 0; }
        p = end; return v;
    }
};
}

class Calculator : public Tool {
    std::string _expr;
    std::string _result;
    bool _err = false;
public:
    const char* name() const override { return "Calculator"; }
    Icon icon() const override { return Icon::Hash; }
    const char* blurb() const override { return "Type a sum, Enter to solve"; }
    const char* help() const override { return "0-9 . ( )\tType\n+ - * / %\tOperators\nEnter\tEvaluate\nC\tClear\nDel\tBackspace / exit\n"; }
    void open() override { _expr.clear(); _result.clear(); _err = false; }

    void evaluate() {
        if (_expr.empty()) return;
        Eval e{_expr.c_str()};
        double v = e.expr();
        e.skip();
        if (!e.ok || *e.p || std::isnan(v) || std::isinf(v)) { _err = true; _result = "error"; return; }
        _err = false;
        char b[32];
        snprintf(b, sizeof b, "%.10g", v);
        _result = b;
    }

    bool key(const Key& k) override {
        if (k.code == K::Back) {                 // backspace, or exit when empty
            if (_expr.empty()) return false;
            _expr.pop_back(); _err = false; return true;
        }
        if (k.is('c') || k.is('C')) { _expr.clear(); _result.clear(); _err = false; return true; }
        if (k.code == K::Enter) { evaluate(); return true; }
        if (k.code != K::Char) return true;
        char c = k.ch;
        if ((c >= '0' && c <= '9') || c == '.' || c == '+' || c == '-' ||
            c == '*' || c == '/' || c == '%' || c == '(' || c == ')') {
            if (_result.size() && !_err && (c < '0' || c > '9') && c != '.') {
                _expr = _result;             // continue from the last answer with an operator
            } else if (_result.size()) {
                _expr.clear();               // start fresh when a digit follows a result
            }
            _result.clear();
            _expr.push_back(c);
            return true;
        }
        return true;
    }

    void draw(Gfx& g) override {
        g.text(120, shell::TOP + 4, "Calculator", Font::Small, TH.faint, Align::Center);
        // expression
        std::string e = _expr.empty() ? std::string("0") : _expr;
        g.text(232, shell::TOP + 34, e, Font::Body, TH.muted, Align::Right);
        // result
        if (!_result.empty()) {
            g.text(232, shell::TOP + 62, _result, Font::Bold, _err ? TH.bad : TH.text, Align::Right);
        }
        g.text(120, 126, "C clear \xC2\xB7 Del backspace", Font::Small, TH.faint, Align::Center);
    }
};
Tool* calcTool() { static Calculator c; return &c; }
