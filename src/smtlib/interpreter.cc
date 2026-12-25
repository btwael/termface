// SPDX-License-Identifier: MIT
// Part of the termface project. See LICENSE for details.

#include "termface/smtlib/interpreter.hh"

#include <charconv>
#include <functional>
#include <memory>
#include <limits>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace termface::smtlib {
  namespace {

    bool _is_bitvec_builtin(const std::string &name) {
      static const std::unordered_set<std::string> names = {
              "concat",  "bvnot",   "bvredor", "bvredand", "bvand",      "bvor",       "bvxor",  "bvnand",  "bvnor",
              "bvxnor",  "bvcomp",  "bvneg",   "bvadd",    "bvsub",      "bvmul",      "bvudiv", "bvurem",  "bvsdiv",
              "bvsrem",  "bvsmod",  "bvshl",   "bvlshr",   "bvashr",     "bvult",      "bvule",  "bvugt",   "bvuge",
              "bvslt",   "bvsle",   "bvsgt",   "bvsge",    "ubv_to_int", "sbv_to_int", "bvnego", "bvuaddo", "bvsaddo",
              "bvumulo", "bvsmulo", "bvusubo", "bvssubo",  "bvsdivo",    "bv2int"};
      return names.contains(name);
    }

    bool _is_builtin(const std::string &name) {
      static const std::unordered_set<std::string> names = {"true",
                                                            "false",
                                                            "not",
                                                            "and",
                                                            "or",
                                                            "xor",
                                                            "=>",
                                                            "=",
                                                            "distinct",
                                                            "ite",
                                                            "+",
                                                            "-",
                                                            "*",
                                                            "/",
                                                            "div",
                                                            "mod",
                                                            "abs",
                                                            "<",
                                                            "<=",
                                                            ">",
                                                            ">=",
                                                            "to_real",
                                                            "to_int",
                                                            "is_int",
                                                            "select",
                                                            "store",
                                                            "const",
                                                            "SizedArray.select",
                                                            "SizedArray.store",
                                                            "SizedArray.size"};
      return names.contains(name) || _is_bitvec_builtin(name);
    }

    bool _is_builtin_sort(const std::string &name) {
      return name == "Bool" || name == "Int" || name == "Real" || name == "BitVec" || name == "Array" ||
             name == "SizedArray";
    }

    std::size_t _count(const Literal &literal) {
      std::size_t value = 0;
      auto [end, error] = std::from_chars(literal.text.data(), literal.text.data() + literal.text.size(), value);
      if(literal.kind != LiteralKind::numeral || error != std::errc{} ||
         end != literal.text.data() + literal.text.size()) {
        throw InterpretationError("expected a numeral representable as a size", literal.span);
      }
      return value;
    }

    unsigned _index(const Index &index) {
      auto numeral = std::get_if<Literal>(&index);
      if(!numeral) { throw InterpretationError("expected a numeral index", std::get<Symbol>(index).span); }
      auto value = _count(*numeral);
      if(value > std::numeric_limits<unsigned>::max()) {
        throw InterpretationError("bit-vector index is too large", numeral->span);
      }
      return static_cast<unsigned>(value);
    }

    void _arity(std::size_t actual, std::size_t expected, const SourceSpan &span) {
      if(actual != expected) {
        throw InterpretationError(
                "expected " + std::to_string(expected) + " argument(s), received " + std::to_string(actual), span);
      }
    }

    core::Sort _substitute_sort(core::Context &context, const core::Sort &sort,
                                const std::vector<core::Sort> &parameters, const std::vector<core::Sort> &arguments) {
      for(std::size_t i = 0; i < parameters.size(); ++i) {
        if(sort == parameters[i]) { return arguments[i]; }
      }
      if(auto array = std::dynamic_pointer_cast<core::ArraySort>(sort)) {
        return context.Array.sort(_substitute_sort(context, array->index(), parameters, arguments),
                                  _substitute_sort(context, array->element(), parameters, arguments));
      }
      if(auto array = std::dynamic_pointer_cast<core::SizedArraySort>(sort)) {
        return context.SizedArray.sort(_substitute_sort(context, array->element(), parameters, arguments));
      }
      if(auto application = std::dynamic_pointer_cast<core::UninterpretedSort>(sort)) {
        std::vector<core::Sort> substituted;
        for(const auto &argument: application->arguments()) {
          substituted.push_back(_substitute_sort(context, argument, parameters, arguments));
        }
        return std::make_shared<core::UninterpretedSort>(application->name(), std::move(substituted), context);
      }
      return sort;
    }

  } // namespace

  //*-- InterpretationError
  InterpretationError::InterpretationError(std::string message, SourceSpan span)
      : std::runtime_error((span.source ? span.source->name : "<input>") + ":" + std::to_string(span.begin.line) + ":" +
                           std::to_string(span.begin.column) + ": " + message),
        _span(std::move(span)), _message(std::move(message)) {}

  //*-- Interpreter
  Interpreter::Interpreter(core::Context &context) : _context(context) {}
  Interpreter::~Interpreter() = default;

  core::Sort Interpreter::interpret_sort(const Sort &syntax) {
    core::Sort result;
    try {
      result = _interpret_sort(syntax);
    } catch(const std::invalid_argument &error) { throw InterpretationError(error.what(), syntax.span); }
    on_sort(syntax, result);
    return result;
  }

  core::Sort Interpreter::_interpret_sort(const Sort &syntax) {
    const auto &identifier = syntax.identifier;
    const auto &name = identifier.symbol.text;
    if(!identifier.indices.empty()) {
      if(name == "BitVec" && identifier.indices.size() == 1 && syntax.arguments.empty()) {
        return _context.BitVec.sort(_index(identifier.indices.front()));
      }
      throw InterpretationError("unsupported indexed sort '" + name + "'", syntax.span);
    }
    std::vector<core::Sort> arguments;
    for(const auto &argument: syntax.arguments) { arguments.push_back(interpret_sort(argument)); }
    if(auto parameter = _environment.find_sort_parameter(name)) {
      _arity(arguments.size(), 0, syntax.span);
      return parameter;
    }
    if(name == "Bool" || name == "Int" || name == "Real") {
      _arity(arguments.size(), 0, syntax.span);
      return name == "Bool" ? _context.Bool.sort() : name == "Int" ? _context.Int.sort() : _context.Real.sort();
    }
    if(name == "Array") {
      _arity(arguments.size(), 2, syntax.span);
      return _context.Array.sort(arguments[0], arguments[1]);
    }
    if(name == "SizedArray") {
      _arity(arguments.size(), 1, syntax.span);
      return _context.SizedArray.sort(arguments[0]);
    }
    auto binding = _environment.find_sort(name);
    if(!binding) { throw InterpretationError("unknown or unsupported sort '" + name + "'", identifier.span); }
    _arity(arguments.size(), binding->arity, syntax.span);
    if(binding->datatype) { return binding->datatype; }
    if(binding->body) { return _substitute_sort(_context, binding->body, binding->parameters, arguments); }
    return std::make_shared<core::UninterpretedSort>(binding->constructor, std::move(arguments), _context);
  }

  core::Expr Interpreter::interpret_term(const Term &syntax) {
    if(!syntax) { throw std::invalid_argument("term is null"); }
    core::Expr result;
    try {
      result = _interpret_term(syntax);
    } catch(const std::invalid_argument &error) { throw InterpretationError(error.what(), syntax->span); }
    on_term(syntax, result);
    return result;
  }

  core::Expr Interpreter::_interpret_term(const Term &syntax) {
    return std::visit(
            [&](const auto &node) -> core::Expr {
              using T = std::decay_t<decltype(node)>;
              if constexpr(std::is_same_v<T, Literal>) {
                if(node.kind == LiteralKind::numeral) {
                  auto real_only = _logic &&
                                   (_logic->text.ends_with("LRA") || _logic->text.ends_with("NRA") ||
                                    _logic->text.ends_with("RDL")) &&
                                   !_logic->text.ends_with("LIRA") && !_logic->text.ends_with("NIRA");
                  return real_only ? _context.Real.value(node.text)->expr() : _context.Int.value(node.text)->expr();
                }
                if(node.kind == LiteralKind::decimal) { return _context.Real.value(node.text)->expr(); }
                if(node.kind == LiteralKind::binary) { return _context.BitVec.binary(node.text.substr(2))->expr(); }
                if(node.kind == LiteralKind::hexadecimal) {
                  return _context.BitVec.hexadecimal(node.text.substr(2))->expr();
                }
                throw InterpretationError("unsupported literal", node.span);
              } else if constexpr(std::is_same_v<T, QualifiedIdentifier>) {
                return _application(node, {}, false);
              } else if constexpr(std::is_same_v<T, Application>) {
                std::vector<core::Expr> arguments;
                for(const auto &argument: node.arguments) { arguments.push_back(interpret_term(argument)); }
                return _application(node.function, std::move(arguments), true);
              } else if constexpr(std::is_same_v<T, Let>) {
                return _let(node);
              } else if constexpr(std::is_same_v<T, Binder>) {
                return _binder(node);
              } else if constexpr(std::is_same_v<T, Annotated>) {
                return _annotated(node);
              } else {
                return _match(node);
              }
            },
            syntax->value);
  }

  void Interpreter::_require_bool(const core::Expr &term, const SourceSpan &span) const {
    if(!term->sort()->equals(_context.Bool.sort())) { throw InterpretationError("expected a Boolean term", span); }
  }

  core::Expr Interpreter::_source_symbol(const Symbol &name, const core::Sort &sort) {
    auto symbol = _context.constant(name.text, sort);
    _environment._names.emplace(symbol, name);
    return symbol;
  }

  core::Expr Interpreter::_application(const QualifiedIdentifier &syntax, std::vector<core::Expr> arguments,
                                       bool applied) {
    const auto &identifier = syntax.identifier;
    const auto &name = identifier.symbol.text;
    core::Sort qualification;
    if(syntax.qualification) { qualification = interpret_sort(*syntax.qualification); }
    core::Expr result;
    if(!identifier.indices.empty()) {
      if(name == "is" && identifier.indices.size() == 1 && applied) {
        auto constructor = std::get_if<Symbol>(&identifier.indices.front());
        auto binding = constructor ? _environment.find_function(constructor->text) : nullptr;
        if(!binding || !binding->datatype || binding->datatype->kind != DatatypeFunctionBinding::Kind::constructor) {
          throw InterpretationError("unknown datatype tester", identifier.span);
        }
        _arity(arguments.size(), 1, syntax.span);
        result = core::DatatypeType(binding->datatype->sort, _context).is(constructor->text, arguments.front());
      } else if(name.starts_with("bv") && name.size() > 2 && !applied && identifier.indices.size() == 1 &&
                name.find_first_not_of("0123456789", 2) == std::string::npos) {
        _arity(arguments.size(), 0, syntax.span);
        result = _context.BitVec.value(name.substr(2), _index(identifier.indices.front()))->expr();
      } else if(name == "divisible" && identifier.indices.size() == 1 && applied) {
        auto numeral = std::get_if<Literal>(&identifier.indices[0]);
        if(!numeral || numeral->kind != LiteralKind::numeral || numeral->text == "0") {
          throw InterpretationError("divisible expects a positive numeral index", identifier.span);
        }
        _arity(arguments.size(), 1, syntax.span);
        auto divisor = _context.Int.value(numeral->text)->expr();
        result = _context.eq(_context.mod(arguments[0], divisor), _context.Int.value("0")->expr());
      } else {
        if(!applied) { throw InterpretationError("unsupported indexed identifier '" + name + "'", identifier.span); }
        std::vector<unsigned> indices;
        for(const auto &index: identifier.indices) { indices.push_back(_index(index)); }
        auto canonical = name == "int2bv" ? "int_to_bv" : name;
        result = _context.BitVec.apply(canonical, std::move(indices), std::move(arguments));
      }
    } else if(auto local = _environment.find_local(name)) {
      if(applied) { throw InterpretationError("local variable '" + name + "' is not a function", syntax.span); }
      result = local;
    } else if(auto binding = _environment.find_function(name)) {
      _arity(arguments.size(), binding->domain.size(), syntax.span);
      if(applied && binding->domain.empty()) {
        throw InterpretationError("a constant is referenced without parentheses", syntax.span);
      }
      for(std::size_t i = 0; i < arguments.size(); ++i) {
        if(!arguments[i]->sort()->equals(binding->domain[i])) {
          throw InterpretationError("argument " + std::to_string(i + 1) + " has the wrong sort for '" + name + "'",
                                    syntax.span);
        }
      }
      if(binding->datatype) {
        core::DatatypeType datatype(binding->datatype->sort, _context);
        result = binding->datatype->kind == DatatypeFunctionBinding::Kind::constructor
                         ? datatype.make(name, std::move(arguments))
                         : datatype.select(name, arguments.front());
      } else if(binding->body) {
        std::unordered_map<core::Expr, core::Expr> substitutions;
        for(std::size_t i = 0; i < arguments.size(); ++i) {
          substitutions.emplace(binding->parameters[i], arguments[i]);
        }
        result = _context.substitute_free_constants(binding->body, std::move(substitutions));
      } else {
        result = arguments.empty() ? binding->symbol : _context.apply(binding->symbol, std::move(arguments));
      }
    } else if(name == "true" || name == "false") {
      if(applied) { throw InterpretationError("Boolean constants are referenced without parentheses", syntax.span); }
      result = name == "true" ? _context.Bool.True() : _context.Bool.False();
    } else if(name == "const" && qualification) {
      _arity(arguments.size(), 1, syntax.span);
      auto array = std::dynamic_pointer_cast<core::ArraySort>(qualification);
      if(!array || !arguments[0]->sort()->equals(array->element())) {
        throw InterpretationError("array constant qualification does not match its value", syntax.span);
      }
      result = _context.Array.constant(array->index(), arguments[0]);
    } else {
      result = _builtin(name, std::move(arguments), syntax.span);
    }
    if(qualification && !result->sort()->equals(qualification)) {
      throw InterpretationError("sort qualification does not match the term's result", syntax.span);
    }
    return result;
  }

  core::Expr Interpreter::_builtin(const std::string &name, std::vector<core::Expr> arguments, const SourceSpan &span) {
    if(_is_bitvec_builtin(name)) {
      // Some benchmarks use n-ary concat. Keep the core's binary representation.
      if(name == "concat" && arguments.size() > 2) {
        auto result = std::move(arguments[0]);
        for(std::size_t i = 1; i < arguments.size(); ++i) {
          result = _context.BitVec.concat(std::move(result), std::move(arguments[i]));
        }
        return result;
      }
      return _context.BitVec.apply(name == "bv2int" ? "ubv_to_int" : name, std::move(arguments));
    }
    auto size = arguments.size();
    if(name == "not" || name == "abs" || name == "to_real" || name == "to_int" || name == "is_int") {
      _arity(size, 1, span);
      if(name == "not") { return _context.Not(arguments[0]); }
      if(name == "abs") { return _context.abs(arguments[0]); }
      if(name == "to_real") { return _context.to_real(arguments[0]); }
      if(name == "to_int") { return _context.to_int(arguments[0]); }
      return _context.is_int(arguments[0]);
    }
    if(name == "ite") {
      _arity(size, 3, span);
      return _context.ite(arguments[0], arguments[1], arguments[2]);
    }
    if(name == "select" || name == "mod") {
      _arity(size, 2, span);
      return name == "select" ? _context.select(arguments[0], arguments[1]) : _context.mod(arguments[0], arguments[1]);
    }
    if(name == "store") {
      _arity(size, 3, span);
      return _context.store(arguments[0], arguments[1], arguments[2]);
    }
    if(name == "SizedArray.select") {
      _arity(size, 3, span);
      return _context.SizedArray.select(arguments[0], arguments[1], arguments[2]);
    }
    if(name == "SizedArray.store") {
      _arity(size, 3, span);
      return _context.SizedArray.store(arguments[0], arguments[1], arguments[2]);
    }
    if(name == "SizedArray.size") {
      _arity(size, 1, span);
      return _context.SizedArray.size(arguments[0]);
    }
    if(name == "-" && size == 1) { return _context.neg(arguments[0]); }
    if(!_is_builtin(name)) { throw InterpretationError("unknown or unsupported function '" + name + "'", span); }
    if(name == "and" || name == "or" || name == "+") {
      if(size == 0) { throw InterpretationError("'" + name + "' expects at least one argument", span); }
      if(name == "and") { return _context.And(std::move(arguments)); }
      if(name == "or") { return _context.Or(std::move(arguments)); }
      return _context.add(std::move(arguments));
    }
    if(size < 2) { throw InterpretationError("'" + name + "' expects at least two arguments", span); }
    if(name == "xor") { return _context.Xor(std::move(arguments)); }
    if(name == "=") { return _context.eq(std::move(arguments)); }
    if(name == "distinct") { return _context.distinct(std::move(arguments)); }
    if(name == "*") { return _context.mul(std::move(arguments)); }
    if(name == "=>") {
      auto result = arguments.back();
      for(std::size_t i = size - 1; i > 0; --i) { result = _context.implies(arguments[i - 1], result); }
      return result;
    }
    if(name == "-" || name == "div" || name == "/") {
      if(name == "div" && !arguments[0]->sort()->is_int()) {
        throw InterpretationError("'div' expects Int arguments", span);
      }
      if(name == "/" && !arguments[0]->sort()->is_real()) {
        throw InterpretationError("'/' expects Real arguments", span);
      }
      auto result = arguments[0];
      for(std::size_t i = 1; i < size; ++i) {
        result = name == "-" ? _context.sub(result, arguments[i]) : _context.div(result, arguments[i]);
      }
      return result;
    }
    std::vector<core::Expr> comparisons;
    for(std::size_t i = 1; i < size; ++i) {
      if(name == "<") {
        comparisons.push_back(_context.lt(arguments[i - 1], arguments[i]));
      } else if(name == "<=") {
        comparisons.push_back(_context.le(arguments[i - 1], arguments[i]));
      } else if(name == ">") {
        comparisons.push_back(_context.gt(arguments[i - 1], arguments[i]));
      } else if(name == ">=") {
        comparisons.push_back(_context.ge(arguments[i - 1], arguments[i]));
      } else {
        throw InterpretationError("unsupported function '" + name + "'", span);
      }
    }
    return comparisons.size() == 1 ? comparisons[0]
                                   : _context.apply(*_context.Bool.operators.And, std::move(comparisons));
  }

  std::vector<core::Expr> Interpreter::_parameters(const std::vector<SortedVariable> &syntax) {
    std::unordered_set<std::string> names;
    std::vector<core::Expr> parameters;
    for(const auto &parameter: syntax) {
      if(!names.insert(parameter.symbol.text).second) {
        throw InterpretationError("duplicate parameter '" + parameter.symbol.text + "'", parameter.span);
      }
      parameters.push_back(_source_symbol(parameter.symbol, interpret_sort(parameter.sort)));
    }
    return parameters;
  }

  core::Expr Interpreter::_binder(const Binder &syntax) {
    if(syntax.kind == BinderKind::lambda) {
      throw InterpretationError("lambda terms are not supported by the core", syntax.body->span);
    }
    auto parameters = _parameters(syntax.variables);
    _environment._locals.emplace_back();
    core::Expr body;
    try {
      for(std::size_t i = 0; i < parameters.size(); ++i) {
        _environment._locals.back().emplace(syntax.variables[i].symbol.text, parameters[i]);
      }
      body = interpret_term(syntax.body);
      _require_bool(body, syntax.body->span);
    } catch(...) {
      _environment._locals.pop_back();
      throw;
    }
    _environment._locals.pop_back();
    return syntax.kind == BinderKind::forall ? _context.forall(std::move(parameters), std::move(body))
                                             : _context.exists(std::move(parameters), std::move(body));
  }

  core::Expr Interpreter::_let(const Let &syntax) {
    std::unordered_map<std::string, core::Expr> bindings;
    for(const auto &binding: syntax.bindings) {
      if(bindings.contains(binding.symbol.text)) { throw InterpretationError("duplicate let binding", binding.span); }
      // All right-hand sides are interpreted in the outer environment.
      bindings.emplace(binding.symbol.text, interpret_term(binding.value));
    }
    _environment._locals.push_back(std::move(bindings));
    core::Expr body;
    try {
      body = interpret_term(syntax.body);
    } catch(...) {
      _environment._locals.pop_back();
      throw;
    }
    _environment._locals.pop_back();
    return body;
  }

  core::Expr Interpreter::_match(const Match &syntax) {
    auto scrutinee = interpret_term(syntax.term);
    auto sort = std::dynamic_pointer_cast<core::DatatypeSort>(scrutinee->sort());
    if(!sort) { throw InterpretationError("match expects a datatype term", syntax.term->span); }
    core::DatatypeType datatype(sort, _context);
    std::unordered_set<std::string> covered;
    bool catchall = false;
    std::vector<std::pair<core::Expr, core::Expr>> branches;
    core::Sort result_sort;
    for(const auto &branch: syntax.cases) {
      const auto &pattern = branch.pattern;
      core::Expr condition = _context.Bool.True();
      std::unordered_map<std::string, core::Expr> bindings;
      auto constructor = pattern.symbol ? _environment.find_function(pattern.symbol->text) : nullptr;
      bool is_constructor = constructor && constructor->datatype &&
                            constructor->datatype->kind == DatatypeFunctionBinding::Kind::constructor &&
                            constructor->datatype->sort == sort;
      if(is_constructor) {
        const auto &definition = sort->constructors()[constructor->datatype->constructor];
        _arity(pattern.arguments.size(), definition.fields.size(), pattern.span);
        covered.insert(definition.name);
        condition = datatype.is(definition.name, scrutinee);
        for(std::size_t i = 0; i < pattern.arguments.size(); ++i) {
          if(!pattern.arguments[i]) { continue; }
          auto name = pattern.arguments[i]->text;
          if(!bindings.emplace(name, datatype.select(definition.fields[i].name, scrutinee)).second) {
            throw InterpretationError("duplicate match pattern variable", pattern.arguments[i]->span);
          }
        }
      } else {
        if(!pattern.arguments.empty()) { throw InterpretationError("unknown match constructor", pattern.span); }
        catchall = true;
        if(pattern.symbol) { bindings.emplace(pattern.symbol->text, scrutinee); }
      }
      _environment._locals.push_back(std::move(bindings));
      core::Expr body;
      try {
        body = interpret_term(branch.body);
      } catch(...) {
        _environment._locals.pop_back();
        throw;
      }
      _environment._locals.pop_back();
      if(result_sort && !result_sort->equals(body->sort())) {
        throw InterpretationError("match branches have different result sorts", branch.span);
      }
      result_sort = body->sort();
      branches.emplace_back(std::move(condition), std::move(body));
    }
    if(!catchall && covered.size() != sort->constructors().size()) {
      throw InterpretationError("match patterns are not exhaustive", syntax.term->span);
    }
    auto result = branches.back().second;
    for(std::size_t i = branches.size() - 1; i > 0; --i) {
      result = _context.ite(branches[i - 1].first, branches[i - 1].second, std::move(result));
    }
    return result;
  }

  core::Expr Interpreter::_annotated(const Annotated &syntax) {
    // Attributes are metadata. Extensions can inspect them through on_term or on_assert.
    for(const auto &attribute: syntax.attributes) {
      if(attribute.keyword.text != ":named") { continue; }
      auto token = attribute.value ? std::get_if<Token>(&attribute.value->value) : nullptr;
      if(!token || (token->kind != TokenKind::symbol && token->kind != TokenKind::quoted_symbol)) {
        throw InterpretationError(":named expects a symbol", attribute.span);
      }
    }
    return interpret_term(syntax.term);
  }

  void Interpreter::_check_function_name(const Symbol &name) const {
    if(_is_builtin(name.text) || _environment.find_function(name.text)) {
      throw InterpretationError("function or constant '" + name.text + "' is already declared", name.span);
    }
  }

  void Interpreter::_check_sort_name(const Symbol &name) const {
    if(_is_builtin_sort(name.text) || _environment.find_sort(name.text)) {
      throw InterpretationError("sort '" + name.text + "' is already declared", name.span);
    }
  }

  const FunctionBinding &Interpreter::_register_function(FunctionBinding binding) {
    auto &frame = _global_declarations ? _environment._frames.front() : _environment._frames.back();
    auto name = binding.name.text;
    return frame.functions.emplace(std::move(name), std::move(binding)).first->second;
  }

  const SortBinding &Interpreter::_register_sort(SortBinding binding) {
    auto &frame = _global_declarations ? _environment._frames.front() : _environment._frames.back();
    auto name = binding.name.text;
    return frame.sorts.emplace(std::move(name), std::move(binding)).first->second;
  }

  const FunctionBinding &Interpreter::_define_fun(const DefineFun &syntax) {
    if(syntax.recursive) {
      throw InterpretationError("recursive definitions are not supported by the core", syntax.declaration.span);
    }
    const auto &declaration = syntax.declaration;
    _check_function_name(declaration.symbol);
    auto parameters = _parameters(declaration.parameters);
    auto range = interpret_sort(declaration.result);
    std::vector<core::Sort> domain;
    for(const auto &parameter: parameters) { domain.push_back(parameter->sort()); }
    _environment._locals.emplace_back();
    core::Expr body;
    try {
      for(std::size_t i = 0; i < parameters.size(); ++i) {
        _environment._locals.back().emplace(declaration.parameters[i].symbol.text, parameters[i]);
      }
      body = interpret_term(syntax.body);
      if(!body->sort()->equals(range)) {
        throw InterpretationError("definition body has the wrong result sort", syntax.body->span);
      }
    } catch(...) {
      _environment._locals.pop_back();
      throw;
    }
    _environment._locals.pop_back();
    auto symbol = _source_symbol(declaration.symbol, domain.empty() ? range : _context.UF.sort(domain, range));
    return _register_function(
            {declaration.symbol, symbol, std::move(domain), range, std::move(parameters), std::move(body)});
  }

  const SortBinding &Interpreter::_define_sort(const DefineSort &syntax) {
    _check_sort_name(syntax.symbol);
    std::unordered_map<std::string, core::Sort> bindings;
    std::vector<core::Sort> parameters;
    for(const auto &parameter: syntax.parameters) {
      if(bindings.contains(parameter.text)) { throw InterpretationError("duplicate sort parameter", parameter.span); }
      auto sort = std::make_shared<core::UninterpretedSort>(parameter.text, std::vector<core::Sort>{}, _context);
      bindings.emplace(parameter.text, sort);
      parameters.push_back(sort);
    }
    _environment._sort_parameters.push_back(std::move(bindings));
    core::Sort body;
    try {
      body = interpret_sort(syntax.sort);
    } catch(...) {
      _environment._sort_parameters.pop_back();
      throw;
    }
    _environment._sort_parameters.pop_back();
    return _register_sort({syntax.symbol, parameters.size(), {}, std::move(parameters), std::move(body)});
  }

  void Interpreter::_declare_datatypes(const std::vector<SortDeclaration> &sorts,
                                       const std::vector<DatatypeDeclaration> &datatypes) {
    if(sorts.size() != datatypes.size()) { throw std::invalid_argument("datatype declaration count does not match"); }
    auto group = _context.datatypes();
    std::vector<core::DatatypeGroup::Declaration> declarations;
    declarations.reserve(sorts.size());
    std::unordered_map<std::string, core::Sort> references;
    for(std::size_t i = 0; i < sorts.size(); ++i) {
      _check_sort_name(sorts[i].symbol);
      if(_count(sorts[i].arity) != 0 || !datatypes[i].parameters.empty()) {
        throw InterpretationError("parametric datatypes are not supported yet", datatypes[i].span);
      }
      if(references.contains(sorts[i].symbol.text)) {
        throw InterpretationError("duplicate datatype sort", sorts[i].symbol.span);
      }
      declarations.push_back(group.declare(sorts[i].symbol.text));
      references.emplace(sorts[i].symbol.text, declarations.back().ref());
    }

    std::unordered_set<std::string> function_names;
    for(std::size_t i = 0; i < datatypes.size(); ++i) {
      for(const auto &constructor: datatypes[i].constructors) {
        _check_function_name(constructor.symbol);
        if(!function_names.insert(constructor.symbol.text).second) {
          throw InterpretationError("duplicate datatype function", constructor.symbol.span);
        }
        std::vector<core::DatatypeSort::Field> fields;
        for(const auto &selector: constructor.selectors) {
          _check_function_name(selector.symbol);
          if(!function_names.insert(selector.symbol.text).second) {
            throw InterpretationError("duplicate datatype function", selector.symbol.span);
          }
          core::Sort field_sort;
          const auto &name = selector.sort.identifier.symbol.text;
          if(auto found = references.find(name); found != references.end()) {
            if(!selector.sort.identifier.indices.empty() || !selector.sort.arguments.empty()) {
              throw InterpretationError("recursive datatype sort must be unparameterized", selector.sort.span);
            }
            field_sort = found->second;
            on_sort(selector.sort, field_sort);
          } else {
            field_sort = interpret_sort(selector.sort);
          }
          fields.push_back({selector.symbol.text, std::move(field_sort)});
        }
        declarations[i].add_constructor(constructor.symbol.text, std::move(fields));
      }
    }
    auto types = group.build();
    for(std::size_t i = 0; i < sorts.size(); ++i) {
      _register_sort({sorts[i].symbol, 0, {}, {}, {}, types.at(sorts[i].symbol.text).sort()});
    }
    for(std::size_t i = 0; i < datatypes.size(); ++i) {
      auto datatype = types.at(sorts[i].symbol.text);
      for(std::size_t j = 0; j < datatypes[i].constructors.size(); ++j) {
        const auto &constructor = datatypes[i].constructors[j];
        std::vector<core::Sort> domain;
        for(const auto &field: datatype.sort()->constructors()[j].fields) { domain.push_back(field.sort); }
        auto value = domain.empty() ? datatype.make(constructor.symbol.text) : core::Expr{};
        _register_function({constructor.symbol,
                            std::move(value),
                            std::move(domain),
                            datatype.sort(),
                            {},
                            {},
                            DatatypeFunctionBinding{DatatypeFunctionBinding::Kind::constructor, datatype.sort(), j}});
        for(std::size_t k = 0; k < constructor.selectors.size(); ++k) {
          const auto &selector = constructor.selectors[k];
          _register_function({selector.symbol,
                              {},
                              {datatype.sort()},
                              datatype.sort()->constructors()[j].fields[k].sort,
                              {},
                              {},
                              DatatypeFunctionBinding{DatatypeFunctionBinding::Kind::selector, datatype.sort(), j, k}});
        }
      }
    }
  }

  void Interpreter::interpret(const Script &script) {
    for(const auto &command: script.commands) { interpret(command); }
  }

  void Interpreter::interpret(const Command &syntax) {
    if(_exited) { throw InterpretationError("command after exit", syntax.span); }
    try {
      _interpret_command(syntax);
    } catch(const InterpretationError &error) {
      if(!error.span().source) { throw InterpretationError(error.message(), syntax.span); }
      throw;
    } catch(const std::invalid_argument &error) { throw InterpretationError(error.what(), syntax.span); }
    on_command(syntax);
  }

  void Interpreter::_interpret_command(const Command &syntax) {
    std::visit(
            [&](const auto &node) {
              using T = std::decay_t<decltype(node)>;
              if constexpr(std::is_same_v<T, DeclareSort>) {
                _check_sort_name(node.symbol);
                auto arity = _count(node.arity);
                auto &binding = _register_sort({node.symbol, arity, node.symbol.text, {}, {}});
                _started = true;
                on_declare_sort(node, binding);
              } else if constexpr(std::is_same_v<T, DeclareDatatype>) {
                auto arity = Literal{LiteralKind::numeral, "0", node.symbol.span};
                _declare_datatypes({SortDeclaration{node.symbol, arity, node.symbol.span}}, {node.datatype});
                _started = true;
              } else if constexpr(std::is_same_v<T, DeclareDatatypes>) {
                _declare_datatypes(node.sorts, node.datatypes);
                _started = true;
              } else if constexpr(std::is_same_v<T, DefineSort>) {
                auto &binding = _define_sort(node);
                _started = true;
                on_define_sort(node, binding);
              } else if constexpr(std::is_same_v<T, DeclareConst>) {
                _check_function_name(node.symbol);
                auto sort = interpret_sort(node.sort);
                auto symbol = _source_symbol(node.symbol, sort);
                auto &binding = _register_function({node.symbol, symbol, {}, sort, {}, {}});
                _started = true;
                on_declare_const(node, binding);
              } else if constexpr(std::is_same_v<T, DeclareFun>) {
                _check_function_name(node.symbol);
                std::vector<core::Sort> domain;
                for(const auto &argument: node.arguments) { domain.push_back(interpret_sort(argument)); }
                auto range = interpret_sort(node.result);
                auto symbol = _source_symbol(node.symbol, domain.empty() ? range : _context.UF.sort(domain, range));
                auto &binding = _register_function({node.symbol, symbol, std::move(domain), range, {}, {}});
                _started = true;
                on_declare_fun(node, binding);
              } else if constexpr(std::is_same_v<T, DefineConst>) {
                _check_function_name(node.symbol);
                auto sort = interpret_sort(node.sort);
                auto body = interpret_term(node.value);
                if(!body->sort()->equals(sort)) {
                  throw InterpretationError("definition body has the wrong result sort", node.value->span);
                }
                auto symbol = _source_symbol(node.symbol, sort);
                auto &binding = _register_function({node.symbol, symbol, {}, sort, {}, body});
                _started = true;
                on_define_const(node, binding);
              } else if constexpr(std::is_same_v<T, DefineFun>) {
                auto &binding = _define_fun(node);
                _started = true;
                on_define_fun(node, binding);
              } else if constexpr(std::is_same_v<T, Assert>) {
                auto formula = interpret_term(node.term);
                _require_bool(formula, node.term->span);
                _assertions.push_back({node.term, formula});
                _started = true;
                on_assert(node, formula);
              } else if constexpr(std::is_same_v<T, Push>) {
                auto levels = _count(node.levels);
                _environment._frames.resize(_environment._frames.size() + levels);
                _assertion_levels.insert(_assertion_levels.end(), levels, _assertions.size());
                _started = true;
                on_push(node, levels);
              } else if constexpr(std::is_same_v<T, Pop>) {
                auto levels = _count(node.levels);
                if(levels > _environment.level()) {
                  throw InterpretationError("pop exceeds the current assertion level", node.levels.span);
                }
                if(levels) {
                  _assertions.resize(_assertion_levels[_assertion_levels.size() - levels]);
                  _assertion_levels.resize(_assertion_levels.size() - levels);
                  _environment._frames.resize(_environment._frames.size() - levels);
                }
                on_pop(node, levels);
              } else if constexpr(std::is_same_v<T, ResetAssertions>) {
                _assertions.clear();
                _assertion_levels = {0};
                if(_global_declarations) {
                  _environment._frames.resize(1);
                } else {
                  _environment._frames = std::vector<Environment::Frame>(1);
                }
                on_reset_assertions(node);
              } else if constexpr(std::is_same_v<T, Reset>) {
                _environment = Environment{};
                _assertions.clear();
                _assertion_levels = {0};
                _logic.reset();
                _global_declarations = false;
                _started = false;
                on_reset(node);
              } else if constexpr(std::is_same_v<T, SetLogic>) {
                if(_logic || _started) {
                  throw InterpretationError("set-logic must precede declarations and assertions", syntax.span);
                }
                _logic = node.logic;
                on_set_logic(node);
              } else if constexpr(std::is_same_v<T, SetInfo>) {
                on_set_info(node);
              } else if constexpr(std::is_same_v<T, SetOption>) {
                if(node.attribute.keyword.text == ":global-declarations") {
                  if(_started || _logic) {
                    throw InterpretationError(":global-declarations must be set before set-logic or declarations",
                                              syntax.span);
                  }
                  auto token = node.attribute.value ? std::get_if<Token>(&node.attribute.value->value) : nullptr;
                  if(!token || token->kind != TokenKind::symbol || (token->text != "true" && token->text != "false")) {
                    throw InterpretationError(":global-declarations expects true or false", node.attribute.span);
                  }
                  _global_declarations = token->text == "true";
                }
                on_set_option(node);
              } else if constexpr(std::is_same_v<T, CheckSat>) {
                _started = true;
                on_check_sat(node);
              } else if constexpr(std::is_same_v<T, CheckSatAssuming>) {
                std::vector<core::Expr> assumptions;
                for(const auto &term: node.assumptions) {
                  auto formula = interpret_term(term);
                  _require_bool(formula, term->span);
                  assumptions.push_back(formula);
                }
                _started = true;
                on_check_sat_assuming(node, assumptions);
              } else if constexpr(std::is_same_v<T, GetValue>) {
                std::vector<core::Expr> terms;
                for(const auto &term: node.terms) { terms.push_back(interpret_term(term)); }
                on_get_value(node, terms);
              } else if constexpr(std::is_same_v<T, GetModel>) {
                on_get_model(node);
              } else if constexpr(std::is_same_v<T, Echo>) {
                on_echo(node);
              } else if constexpr(std::is_same_v<T, Exit>) {
                _exited = true;
                on_exit(node);
              } else if constexpr(std::is_same_v<T, DeclareSortParameter> || std::is_same_v<T, DefineFunsRec>) {
                throw InterpretationError(
                        "polymorphic declarations and recursive definitions are not supported by the core",
                        syntax.span);
              } else {
                on_request(syntax);
              }
            },
            syntax.value);
  }

  void Interpreter::on_sort(const Sort &, const core::Sort &) {}
  void Interpreter::on_term(const Term &, const core::Expr &) {}
  void Interpreter::on_declare_sort(const DeclareSort &, const SortBinding &) {}
  void Interpreter::on_define_sort(const DefineSort &, const SortBinding &) {}
  void Interpreter::on_declare_const(const DeclareConst &, const FunctionBinding &) {}
  void Interpreter::on_declare_fun(const DeclareFun &, const FunctionBinding &) {}
  void Interpreter::on_define_const(const DefineConst &, const FunctionBinding &) {}
  void Interpreter::on_define_fun(const DefineFun &, const FunctionBinding &) {}
  void Interpreter::on_assert(const Assert &, const core::Expr &) {}
  void Interpreter::on_push(const Push &, std::size_t) {}
  void Interpreter::on_pop(const Pop &, std::size_t) {}
  void Interpreter::on_reset(const Reset &) {}
  void Interpreter::on_reset_assertions(const ResetAssertions &) {}
  void Interpreter::on_set_logic(const SetLogic &) {}
  void Interpreter::on_set_info(const SetInfo &) {}
  void Interpreter::on_exit(const Exit &) {}
  void Interpreter::on_command(const Command &) {}

  void Interpreter::on_set_option(const SetOption &syntax) {
    if(syntax.attribute.keyword.text != ":global-declarations") {
      throw InterpretationError("option requires an application handler", syntax.attribute.span);
    }
  }

  void Interpreter::on_echo(const Echo &syntax) {
    throw InterpretationError("echo requires an application handler", syntax.text.span);
  }
  void Interpreter::on_check_sat(const CheckSat &) {
    throw InterpretationError("check-sat requires an application handler", {});
  }
  void Interpreter::on_check_sat_assuming(const CheckSatAssuming &, std::span<const core::Expr>) {
    throw InterpretationError("check-sat-assuming requires an application handler", {});
  }
  void Interpreter::on_get_value(const GetValue &, std::span<const core::Expr>) {
    throw InterpretationError("get-value requires an application handler", {});
  }
  void Interpreter::on_get_model(const GetModel &) {
    throw InterpretationError("get-model requires an application handler", {});
  }
  void Interpreter::on_request(const Command &syntax) {
    throw InterpretationError("request requires an application handler", syntax.span);
  }

} // namespace termface::smtlib
