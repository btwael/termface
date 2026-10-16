// SPDX-License-Identifier: MIT
// Part of the termface project. See LICENSE for details.

#include "termface/core/context.hh"

#include <algorithm>
#include <limits>
#include <stdexcept>
#include <string_view>

namespace termface::core {
  namespace {

    unsigned _width(const Sort &sort) {
      auto bit_vector = std::dynamic_pointer_cast<BitVecSort>(sort);
      if(!bit_vector) { throw std::invalid_argument("expected a bit-vector sort"); }
      return bit_vector->width();
    }

    bool _same_width(const std::vector<Sort> &domain, std::size_t minimum) {
      if(domain.size() < minimum || !domain.front()->is_bit_vector()) { return false; }
      return std::all_of(domain.begin(), domain.end(), [&](const Sort &sort) { return sort->equals(domain.front()); });
    }

    bool _contains(std::string_view name, std::initializer_list<std::string_view> names) {
      return std::find(names.begin(), names.end(), name) != names.end();
    }

    bool _known(std::string_view name, std::size_t indices) {
      if(indices == 2) { return name == "extract"; }
      if(indices == 1) {
        return _contains(name, {"repeat", "zero_extend", "sign_extend", "rotate_left", "rotate_right", "int_to_bv"});
      }
      if(indices != 0) { return false; }
      return _contains(name, {"concat",  "bvnot",   "bvredor", "bvredand",   "bvand",      "bvor",   "bvxor",
                              "bvnand",  "bvnor",   "bvxnor",  "bvcomp",     "bvneg",      "bvadd",  "bvsub",
                              "bvmul",   "bvudiv",  "bvurem",  "bvsdiv",     "bvsrem",     "bvsmod", "bvshl",
                              "bvlshr",  "bvashr",  "bvult",   "bvule",      "bvugt",      "bvuge",  "bvslt",
                              "bvsle",   "bvsgt",   "bvsge",   "ubv_to_int", "sbv_to_int", "bvnego", "bvuaddo",
                              "bvsaddo", "bvumulo", "bvsmulo", "bvusubo",    "bvssubo",    "bvsdivo"});
    }

    bool _accepts(const Context &context, std::string_view name, const std::vector<unsigned> &indices,
                  const std::vector<Sort> &domain) {
      if(name == "int_to_bv") { return domain.size() == 1 && domain.front()->equals(context.Int.sort()); }
      if(name == "concat") {
        return domain.size() == 2 && domain.at(0)->is_bit_vector() && domain.at(1)->is_bit_vector() &&
               _width(domain.at(0)) <= std::numeric_limits<unsigned>::max() - _width(domain.at(1));
      }
      if(name == "extract") {
        return domain.size() == 1 && domain.front()->is_bit_vector() && indices.at(0) >= indices.at(1) &&
               indices.at(0) < _width(domain.front());
      }
      if(name == "repeat") {
        return domain.size() == 1 && domain.front()->is_bit_vector() && indices.at(0) > 0 &&
               _width(domain.front()) <= std::numeric_limits<unsigned>::max() / indices.at(0);
      }
      if(name == "zero_extend" || name == "sign_extend") {
        return domain.size() == 1 && domain.front()->is_bit_vector() &&
               _width(domain.front()) <= std::numeric_limits<unsigned>::max() - indices.at(0);
      }
      if(name == "rotate_left" || name == "rotate_right" || name == "bvnot" || name == "bvneg" || name == "bvredor" ||
         name == "bvredand" || name == "ubv_to_int" || name == "sbv_to_int" || name == "bvnego") {
        return domain.size() == 1 && domain.front()->is_bit_vector();
      }
      if(_contains(name, {"bvand", "bvor", "bvxor", "bvadd", "bvmul"})) { return _same_width(domain, 2); }
      return domain.size() == 2 && _same_width(domain, 2);
    }

    bool _is_predicate(std::string_view name) {
      return _contains(name, {"bvult", "bvule", "bvugt", "bvuge", "bvslt", "bvsle", "bvsgt", "bvsge", "bvnego",
                              "bvuaddo", "bvsaddo", "bvumulo", "bvsmulo", "bvusubo", "bvssubo", "bvsdivo"});
    }

    std::string _decimal_bits(std::string decimal, unsigned width) {
      if(decimal.empty() || decimal.find_first_not_of("0123456789") != std::string::npos) {
        throw std::invalid_argument("invalid decimal bit-vector value");
      }
      std::string bits;
      while(decimal != "0") {
        unsigned carry = 0;
        std::string quotient;
        for(char digit: decimal) {
          unsigned current = carry * 10 + static_cast<unsigned>(digit - '0');
          if(!quotient.empty() || current / 2 != 0) { quotient += static_cast<char>('0' + current / 2); }
          carry = current % 2;
        }
        bits += static_cast<char>('0' + carry);
        if(bits.size() > width) { throw std::invalid_argument("bit-vector value exceeds its width"); }
        decimal = quotient.empty() ? "0" : std::move(quotient);
      }
      bits.resize(width, '0');
      std::reverse(bits.begin(), bits.end());
      return bits;
    }

    std::string _decimal(const std::string &bits) {
      std::string digits = "0";
      for(char bit: bits) {
        unsigned carry = static_cast<unsigned>(bit - '0');
        for(auto digit = digits.rbegin(); digit != digits.rend(); ++digit) {
          unsigned next = static_cast<unsigned>(*digit - '0') * 2 + carry;
          *digit = static_cast<char>('0' + next % 10);
          carry = next / 10;
        }
        if(carry != 0) { digits.insert(digits.begin(), static_cast<char>('0' + carry)); }
      }
      return digits;
    }

    std::string _add(const std::string &left, const std::string &right) {
      std::string result(left.size(), '0');
      unsigned carry = 0;
      for(std::size_t i = left.size(); i > 0; --i) {
        unsigned sum = static_cast<unsigned>(left[i - 1] - '0') + static_cast<unsigned>(right[i - 1] - '0') + carry;
        result[i - 1] = static_cast<char>('0' + sum % 2);
        carry = sum / 2;
      }
      return result;
    }

    std::string _neg(std::string bits) {
      for(char &bit: bits) { bit = bit == '0' ? '1' : '0'; }
      return _add(bits, std::string(bits.size() - 1, '0') + '1');
    }

    std::string _sub(const std::string &left, const std::string &right) { return _add(left, _neg(right)); }

    std::string _mul(const std::string &left, const std::string &right) {
      std::string result(left.size(), '0');
      for(std::size_t i = 0; i < right.size(); ++i) {
        if(right[right.size() - 1 - i] == '1') { result = _add(result, left.substr(i) + std::string(i, '0')); }
      }
      return result;
    }

    std::pair<std::string, std::string> _divmod(const std::string &left, const std::string &right) {
      std::string quotient(left.size(), '0');
      if(right.find('1') == std::string::npos) { return {std::string(left.size(), '1'), left}; }
      std::string remainder(left.size() + 1, '0');
      std::string divisor = '0' + right;
      for(std::size_t i = 0; i < left.size(); ++i) {
        remainder = remainder.substr(1) + left[i];
        if(remainder >= divisor) {
          remainder = _sub(remainder, divisor);
          quotient[i] = '1';
        }
      }
      return {quotient, remainder.substr(1)};
    }

    unsigned _bounded_shift(const std::string &bits, unsigned bound) {
      unsigned amount = 0;
      for(char bit: bits) {
        if(amount >= bound || amount > (bound - static_cast<unsigned>(bit - '0')) / 2) { return bound; }
        amount = amount * 2 + static_cast<unsigned>(bit - '0');
      }
      return amount;
    }

    std::optional<Value> _evaluate(Context &context, const std::string &name, const std::vector<unsigned> &indices,
                                   const std::vector<Value> &arguments) {
      if(name == "int_to_bv") {
        auto integer = std::dynamic_pointer_cast<IntValue>(arguments.at(0));
        if(!integer) { return std::nullopt; }
        auto decimal = integer->value();
        bool negative = !decimal.empty() && decimal.front() == '-';
        if(negative) { decimal.erase(decimal.begin()); }
        if(decimal.empty() || decimal.find_first_not_of("0123456789") != std::string::npos) { return std::nullopt; }
        std::string bits(indices.at(0), '0');
        while(decimal != "0") {
          unsigned carry = 0;
          std::string quotient;
          for(char digit: decimal) {
            unsigned next = carry * 10 + static_cast<unsigned>(digit - '0');
            if(!quotient.empty() || next / 2 != 0) { quotient += static_cast<char>('0' + next / 2); }
            carry = next % 2;
          }
          std::rotate(bits.begin(), bits.begin() + 1, bits.end());
          bits.back() = static_cast<char>('0' + carry);
          decimal = quotient.empty() ? "0" : std::move(quotient);
        }
        if(negative) { bits = _neg(std::move(bits)); }
        return context.BitVec.binary(std::move(bits));
      }

      std::vector<std::string> values;
      values.reserve(arguments.size());
      for(const auto &argument: arguments) {
        auto bit_vector = std::dynamic_pointer_cast<BitVecValue>(argument);
        if(!bit_vector) { return std::nullopt; }
        values.push_back(bit_vector->bits());
      }
      const auto &a = values.front();
      const auto &b = values.size() > 1 ? values.at(1) : a;
      auto bv = [&](std::string bits) -> Value { return context.BitVec.binary(std::move(bits)); };
      auto boolean = [&](bool result) -> Value { return context.Bool.value(result); };
      bool signed_less = (a.front() != b.front()) ? a.front() == '1' : a < b;
      if(name == "ubv_to_int" || name == "sbv_to_int") {
        bool negative = name == "sbv_to_int" && a.front() == '1';
        auto magnitude = negative ? _neg(a) : a;
        auto decimal = _decimal(magnitude);
        return context.Int.value(negative && decimal != "0" ? "-" + decimal : decimal);
      }
      if(name == "bvnot") {
        auto result = a;
        for(char &bit: result) { bit = bit == '0' ? '1' : '0'; }
        return bv(std::move(result));
      }
      if(name == "bvneg") { return bv(_neg(a)); }
      if(name == "bvredor") { return bv(a.find('1') == std::string::npos ? "0" : "1"); }
      if(name == "bvredand") { return bv(a.find('0') == std::string::npos ? "1" : "0"); }
      if(name == "bvand" || name == "bvor" || name == "bvxor" || name == "bvnand" || name == "bvnor" ||
         name == "bvxnor") {
        auto result = a;
        for(std::size_t j = 1; j < values.size(); ++j) {
          for(std::size_t i = 0; i < result.size(); ++i) {
            bool x = result[i] == '1', y = values[j][i] == '1';
            result[i] = (name == "bvand" || name == "bvnand" ? x && y
                         : name == "bvor" || name == "bvnor" ? x || y
                                                             : x != y)
                                ? '1'
                                : '0';
          }
        }
        if(name == "bvnand" || name == "bvnor" || name == "bvxnor") {
          for(char &bit: result) { bit = bit == '0' ? '1' : '0'; }
        }
        return bv(std::move(result));
      }
      if(name == "bvadd" || name == "bvmul") {
        auto result = a;
        for(std::size_t i = 1; i < values.size(); ++i) {
          result = name == "bvadd" ? _add(result, values[i]) : _mul(result, values[i]);
        }
        return bv(std::move(result));
      }
      if(name == "bvsub") { return bv(_sub(a, b)); }
      if(name == "bvudiv" || name == "bvurem") {
        auto [quotient, remainder] = _divmod(a, b);
        return bv(name == "bvudiv" ? quotient : remainder);
      }
      if(name == "bvsdiv" || name == "bvsrem" || name == "bvsmod") {
        bool left_negative = a.front() == '1', right_negative = b.front() == '1';
        auto [quotient, remainder] = _divmod(left_negative ? _neg(a) : a, right_negative ? _neg(b) : b);
        if(left_negative != right_negative) { quotient = _neg(std::move(quotient)); }
        if(left_negative) { remainder = _neg(std::move(remainder)); }
        if(name == "bvsmod" && remainder.find('1') != std::string::npos && left_negative != right_negative) {
          remainder = _add(remainder, b);
        }
        return bv(name == "bvsdiv" ? quotient : remainder);
      }
      if(name == "bvshl" || name == "bvlshr" || name == "bvashr") {
        unsigned amount = _bounded_shift(b, static_cast<unsigned>(a.size()));
        if(name == "bvshl") { return bv(a.substr(amount) + std::string(amount, '0')); }
        return bv(std::string(amount, name == "bvashr" ? a.front() : '0') + a.substr(0, a.size() - amount));
      }
      if(name == "concat") { return bv(a + b); }
      if(name == "extract") { return bv(a.substr(a.size() - indices.at(0) - 1, indices.at(0) - indices.at(1) + 1)); }
      if(name == "repeat") {
        std::string result;
        for(unsigned i = 0; i < indices.at(0); ++i) { result += a; }
        return bv(std::move(result));
      }
      if(name == "zero_extend" || name == "sign_extend") {
        return bv(std::string(indices.at(0), name == "zero_extend" ? '0' : a.front()) + a);
      }
      if(name == "rotate_left" || name == "rotate_right") {
        unsigned amount = indices.at(0) % static_cast<unsigned>(a.size());
        if(name == "rotate_left") { return bv(a.substr(amount) + a.substr(0, amount)); }
        return bv(a.substr(a.size() - amount) + a.substr(0, a.size() - amount));
      }
      if(name == "bvcomp") { return bv(a == b ? "1" : "0"); }
      if(name == "bvult") { return boolean(a < b); }
      if(name == "bvule") { return boolean(a <= b); }
      if(name == "bvugt") { return boolean(a > b); }
      if(name == "bvuge") { return boolean(a >= b); }
      if(name == "bvslt") { return boolean(signed_less); }
      if(name == "bvsle") { return boolean(signed_less || a == b); }
      if(name == "bvsgt") { return boolean(!signed_less && a != b); }
      if(name == "bvsge") { return boolean(!signed_less); }
      if(name == "bvnego") { return boolean(a.front() == '1' && a.find('1', 1) == std::string::npos); }
      if(name == "bvusubo") { return boolean(a < b); }
      if(name == "bvsdivo") {
        return boolean(a.front() == '1' && a.find('1', 1) == std::string::npos && b.find('0') == std::string::npos);
      }
      if(name == "bvuaddo") { return boolean(_add('0' + a, '0' + b).front() == '1'); }
      if(name == "bvsaddo" || name == "bvssubo") {
        auto result = name == "bvsaddo" ? _add(a, b) : _sub(a, b);
        bool overflow = name == "bvsaddo" ? a.front() == b.front() && result.front() != a.front()
                                          : a.front() != b.front() && result.front() != a.front();
        return boolean(overflow);
      }
      if(name == "bvumulo" || name == "bvsmulo") {
        std::string left =
                name == "bvsmulo" && a.front() == '1' ? std::string(a.size(), '1') + a : std::string(a.size(), '0') + a;
        std::string right =
                name == "bvsmulo" && b.front() == '1' ? std::string(b.size(), '1') + b : std::string(b.size(), '0') + b;
        auto product = _mul(left, right);
        char expected = name == "bvsmulo" ? product[a.size()] : '0';
        return boolean(product.substr(0, a.size()) != std::string(a.size(), expected));
      }
      return std::nullopt;
    }

  } // namespace

  //*-- Context::BitVecContext
  Sort Context::BitVecContext::sort(unsigned width) const {
    if(width == 0) { throw std::invalid_argument("bit-vector width must be positive"); }
    auto &entry = _sorts[width];
    if(!entry) { entry = std::make_shared<BitVecSort>(width, _context); }
    return entry;
  }

  Expr Context::BitVecContext::constant(std::string name, unsigned width) const {
    return _context.constant(std::move(name), sort(width));
  }

  Value Context::BitVecContext::value(std::string decimal, unsigned width) const {
    auto bit_sort = std::dynamic_pointer_cast<BitVecSort>(sort(width));
    return std::make_shared<BitVecValue>(bit_sort, _decimal_bits(std::move(decimal), width), _context);
  }

  Value Context::BitVecContext::binary(std::string bits) const {
    if(bits.empty() || bits.size() > std::numeric_limits<unsigned>::max()) {
      throw std::invalid_argument("invalid binary bit-vector value");
    }
    auto bit_sort = std::dynamic_pointer_cast<BitVecSort>(sort(static_cast<unsigned>(bits.size())));
    return std::make_shared<BitVecValue>(bit_sort, std::move(bits), _context);
  }

  Value Context::BitVecContext::hexadecimal(std::string digits) const {
    if(digits.empty() || digits.size() > std::numeric_limits<unsigned>::max() / 4) {
      throw std::invalid_argument("invalid hexadecimal bit-vector value");
    }
    std::string bits;
    bits.reserve(digits.size() * 4);
    for(char digit: digits) {
      unsigned value = digit >= '0' && digit <= '9'   ? static_cast<unsigned>(digit - '0')
                       : digit >= 'a' && digit <= 'f' ? static_cast<unsigned>(digit - 'a' + 10)
                       : digit >= 'A' && digit <= 'F' ? static_cast<unsigned>(digit - 'A' + 10)
                                                      : 16;
      if(value == 16) { throw std::invalid_argument("invalid hexadecimal bit-vector digit"); }
      for(int shift = 3; shift >= 0; --shift) { bits += (value & (1u << shift)) != 0 ? '1' : '0'; }
    }
    return binary(std::move(bits));
  }

  Expr Context::BitVecContext::apply(std::string name, std::vector<Expr> arguments) const {
    return apply(std::move(name), {}, std::move(arguments));
  }

  Expr Context::BitVecContext::apply(std::string name, std::vector<unsigned> indices,
                                     std::vector<Expr> arguments) const {
    if(!_known(name, indices.size())) { throw std::invalid_argument("unknown bit-vector operator: " + name); }
    if(name == "int_to_bv" && indices.front() == 0) {
      throw std::invalid_argument("bit-vector width must be positive");
    }
    auto key = std::make_pair(name, indices);
    auto found = _operators.find(key);
    if(found == _operators.end()) {
      std::string printed = name;
      if(!indices.empty()) {
        printed = "(_ " + name;
        for(unsigned index: indices) { printed += " " + std::to_string(index); }
        printed += ")";
      }
      auto op = OperatorBuilder(_context)
                        .lambda_domain([context = &_context, name, indices](const std::vector<Sort> &domain) {
                          return _accepts(*context, name, indices, domain);
                        })
                        .range_from_domain([context = &_context, name, indices](const std::vector<Sort> &domain) {
                          if(name == "ubv_to_int" || name == "sbv_to_int") { return context->Int.sort(); }
                          if(_is_predicate(name)) { return context->Bool.sort(); }
                          if(name == "int_to_bv") { return context->BitVec.sort(indices.at(0)); }
                          if(name == "bvcomp" || name == "bvredor" || name == "bvredand") {
                            return context->BitVec.sort(1);
                          }
                          unsigned width = name == "concat"    ? _width(domain.at(0)) + _width(domain.at(1))
                                           : name == "extract" ? indices.at(0) - indices.at(1) + 1
                                           : name == "repeat"  ? _width(domain.at(0)) * indices.at(0)
                                           : name == "zero_extend" || name == "sign_extend"
                                                   ? _width(domain.at(0)) + indices.at(0)
                                                   : _width(domain.at(0));
                          return context->BitVec.sort(width);
                        })
                        .evaluate([context = &_context, name, indices](const std::vector<Value> &values) {
                          return _evaluate(*context, name, indices, values);
                        })
                        .build(std::move(printed));
      _operations.emplace(op.get(), Operation{name, indices});
      found = _operators.emplace(std::move(key), std::move(op)).first;
    }
    return _context.apply(*found->second, std::move(arguments));
  }

  Expr Context::BitVecContext::extract(unsigned high, unsigned low, Expr operand) const {
    return apply("extract", {high, low}, {std::move(operand)});
  }

  Expr Context::BitVecContext::concat(Expr left, Expr right) const {
    return apply("concat", {std::move(left), std::move(right)});
  }

  Expr Context::BitVecContext::zero_extend(unsigned amount, Expr operand) const {
    return apply("zero_extend", {amount}, {std::move(operand)});
  }

  Expr Context::BitVecContext::sign_extend(unsigned amount, Expr operand) const {
    return apply("sign_extend", {amount}, {std::move(operand)});
  }

  Expr Context::BitVecContext::add(Expr left, Expr right) const {
    return apply("bvadd", {std::move(left), std::move(right)});
  }

  Expr Context::BitVecContext::sub(Expr left, Expr right) const {
    return apply("bvsub", {std::move(left), std::move(right)});
  }

  Expr Context::BitVecContext::mul(Expr left, Expr right) const {
    return apply("bvmul", {std::move(left), std::move(right)});
  }

  Expr Context::BitVecContext::neg(Expr operand) const { return apply("bvneg", {std::move(operand)}); }

  Expr Context::BitVecContext::ult(Expr left, Expr right) const {
    return apply("bvult", {std::move(left), std::move(right)});
  }

  Expr Context::BitVecContext::ule(Expr left, Expr right) const {
    return apply("bvule", {std::move(left), std::move(right)});
  }

  Expr Context::BitVecContext::slt(Expr left, Expr right) const {
    return apply("bvslt", {std::move(left), std::move(right)});
  }

  Expr Context::BitVecContext::sle(Expr left, Expr right) const {
    return apply("bvsle", {std::move(left), std::move(right)});
  }

  Expr Context::BitVecContext::int_to_bv(unsigned width, Expr operand) const {
    return apply("int_to_bv", {width}, {std::move(operand)});
  }

  const Context::BitVecContext::Operation *Context::BitVecContext::operation(const Operator *op) const {
    auto found = _operations.find(op);
    return found == _operations.end() ? nullptr : &found->second;
  }

} // namespace termface::core
