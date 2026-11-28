#include "parser.h"
#include "error.h"
#include "opcode.h"
#include "math_utils.h"
#include <iostream>
#include <iomanip>
#include <sstream>
#include <cmath>
#include <array>
#include <algorithm>
Parser::ParseRule Parser::rules[(uint8_t)TokenType::COUNT];
void Parser::InitRules()
{
	using enum Precedense;
	for (int i = 0; i < (uint8_t)TokenType::COUNT; ++i) {
		rules[i] = { nullptr,nullptr,PREC_NONE };
	}
	rules[(uint8_t)TokenType::NUMBER] = { &Parser::NudNumber,nullptr,PREC_NONE };
	rules[(uint8_t)TokenType::IDENT] = { &Parser::NudIdent,nullptr,PREC_NONE };
	rules[(uint8_t)TokenType::LPAREN] = { &Parser::NudParen,&Parser::LedParen,PREC_CALL };
	rules[(uint8_t)TokenType::MINUS] = { &Parser::NudMinus,&Parser::LedMinus,PREC_SUM };
	rules[(uint8_t)TokenType::NOT] = { &Parser::NudNot,&Parser::LedFact,PREC_FACT };
	rules[(uint8_t)TokenType::DIFF] = { &Parser::NudDiff,nullptr,PREC_CALL };
	rules[(uint8_t)TokenType::PLUS] = { nullptr,&Parser::LedPlus,PREC_SUM };
	rules[(uint8_t)TokenType::MULTI] = { nullptr,&Parser::LedMulti,PREC_PRODUCT };
	rules[(uint8_t)TokenType::PERCENT] = { nullptr,&Parser::LedMod,PREC_PRODUCT };
	rules[(uint8_t)TokenType::HAT] = { nullptr,&Parser::LedHat,PREC_POW };
	rules[(uint8_t)TokenType::LESS] = { nullptr,&Parser::LedLess,PREC_COMPARE };
	rules[(uint8_t)TokenType::GREATER] = { nullptr,&Parser::LedGreater,PREC_COMPARE };
	rules[(uint8_t)TokenType::LE] = { nullptr,&Parser::LedLE,PREC_COMPARE };
	rules[(uint8_t)TokenType::GE] = { nullptr,&Parser::LedGE,PREC_COMPARE };
	rules[(uint8_t)TokenType::EE] = { nullptr,&Parser::LedEE,PREC_EQUALITY };
	rules[(uint8_t)TokenType::NE] = { nullptr,&Parser::LedNE,PREC_EQUALITY };
	rules[(uint8_t)TokenType::PLUS_PLUS] = { &Parser::NudInc,&Parser::LedInc,PREC_CALL };
	rules[(uint8_t)TokenType::MINUS_MINUS] = { &Parser::NudDec,&Parser::LedDec,PREC_CALL };
	rules[(uint8_t)TokenType::PLUS_EQUAL] = { nullptr,&Parser::LedAddEqual,PREC_SUM };
	rules[(uint8_t)TokenType::MINUS_EQUAL] = { nullptr,&Parser::LedSubEqual,PREC_SUM };
	rules[(uint8_t)TokenType::STAR_EQUAL] = { nullptr,&Parser::LedMulEqual,PREC_PRODUCT };
	rules[(uint8_t)TokenType::SLASH_EQUAL] = { nullptr,&Parser::LedDivEqual,PREC_PRODUCT };
	rules[(uint8_t)TokenType::DIV] = { nullptr,&Parser::LedDiv,PREC_PRODUCT };
	rules[(uint8_t)TokenType::EQUAL] = { nullptr,&Parser::LedAssign,PREC_ASSIGN };
}
void Parser::Parse() {
	while (!IsAtEnd()) {
		ParseStatement();
	}
	if (isDebug) {
		std::cout << "Parsing succeeded" << '\n';
	}
}
std::vector<Instr>& Parser::GetBin() {
	return emitter.GetBin();
}
ExprResult Parser::ParseStatement() {
	ExprResult result;
	switch (currentToken->type) {
	case (TokenType::DEBUG):
		isDebug = true;
		Expect(TokenType::DEBUG);
		break;
	case(TokenType::ANS):
	{
		Expect(TokenType::ANS);
		Expect(TokenType::EQUAL);
		ExprResult right = ParseExpression(+Precedense::PREC_ASSIGN - 1);
		uint16_t dst = regAlloc.Alloc();
		if (right.type == Type::CONST) {
			emitter.Emit4(OpCode::MOVK, dst, AddConst(right.value));
		}
		else if (right.type == Type::REG) {
			emitter.Emit4(OpCode::MOVR, dst, right.reg);
			regAlloc.DeleteReg(right.reg);
		}
		emitter.Emit4(OpCode::ANS, dst);
		break;
	}
	case(TokenType::COUT):
	{
		Expect(TokenType::COUT);
		Expect(TokenType::EQUAL);
		ExprResult right = ParseExpression(+Precedense::PREC_ASSIGN - 1);
		emitter.Emit4(OpCode::COUT, right.strIdx);
		break;
	}
	case(TokenType::DRAW):
	{
		Expect(TokenType::DRAW);
		Expect(TokenType::LPAREN);
		Token* func = Expect(TokenType::IDENT);
		Expect(TokenType::COMMA);
		ExprResult minX = ParseExpression();
		Expect(TokenType::COMMA);
		ExprResult maxX = ParseExpression();
		Expect(TokenType::COMMA);
		Token* fileName = Expect(TokenType::IDENT);
		Expect(TokenType::RPAREN);
		const Function& function = funcTable.ResolveFunction(func->text);
		if (function.name == "") {
			Error("The function not defined");
		}
		uint16_t funcPos = Adduint32(function.pos);
		emitter.Emit4(OpCode::DRAW, funcPos, AddConst(minX.value), AddConst(maxX.value));
		emitter.Emit4(OpCode::ARG, AddString(fileName->text));
		break;
	}
	case(TokenType::IDENT):
		if (Peek()->type == TokenType::EQUAL) {
			Token* name = Expect(TokenType::IDENT);
			Expect(TokenType::EQUAL);
			ExprResult right = ParseExpression(+Precedense::PREC_ASSIGN - 1);
			Local local = CurrentLocals().ResolveLocal(name->text);
			if (local.name == "") {
				local = CurrentLocals().DefineLocal(name->text);
			}
			if (right.type == Type::CONST) {
				emitter.Emit4(OpCode::MOVK, local.slot, AddConst(right.value));
			}
			else if (right.type == Type::REG) {
				emitter.Emit4(OpCode::MOVR, local.slot, right.reg);
				regAlloc.DeleteReg(right.reg);
			}
		}
		else if (Peek()->type == TokenType::LPAREN) {
			Token* name = Expect(TokenType::IDENT);
			size_t defPos = emitter.Emit4(OpCode::DEF_FUNC, 0);
			Function& func = funcTable.DefineFunction(name->text, emitter.GetCurrentIp());
			localsStack.push_back({});
			CurrentLocals().BeginFunction();
			CurrentLocals().BeginScope();
			regAlloc.FlushRegs();
			Expect(TokenType::LPAREN);
			if (currentToken->type != TokenType::RPAREN) {
				do {
					Token* name = Expect(TokenType::IDENT);
					func.args.push_back(CurrentLocals().DefineLocal(name->text));
				} while (Match(TokenType::COMMA));
			}
			Expect(TokenType::RPAREN);
			Expect(TokenType::EQUAL);
			uint16_t dst = regAlloc.Alloc();
			size_t startPos = pos;
			ExprResult right = ParseExpression(+Precedense::PREC_ASSIGN - 1);
			size_t endPos = pos;
			functions.emplace(name->text, std::make_pair(startPos,endPos - startPos));
			if (right.type == Type::CONST) {
				emitter.Emit4(OpCode::MOVK, dst, AddConst(right.value));
			}
			else if (right.type == Type::REG) {
				emitter.Emit4(OpCode::MOVR, dst, right.reg);
				regAlloc.DeleteReg(right.reg);
			}
			localsStack.pop_back();
			emitter.Emit4(OpCode::END_FUNC,dst);
			emitter.GetInstr(defPos).a = Adduint32(emitter.GetCurrentIp());
		}
		else {
			result = ParseExpression();
		}
		break;
	case (TokenType::FOR):
		ParseFor();
		break;
	case (TokenType::IF):
		ParseIfElse();
		break;
	case (TokenType::LBRACE):
		ParseBlock();
		break;
	default:
		result = ParseExpression();
		break;
	}
	return result;
}
ExprResult Parser::ParseExpression(int precedense)
{ 
	ExprResult left = (this->*rules[(uint8_t)currentToken->type].nud)();
	while (precedense < (int)rules[(uint8_t)currentToken->type].lbp) {
		if (currentToken->line != Peek(-1)->line) break;
		left = (this->*rules[(uint8_t)currentToken->type].led)(left);
	}
	return left;
}
bool Parser::IsAtEnd() {
	return (currentToken == nullptr || pos >= tokens.size() || currentToken->type == TokenType::END_OF_TOKEN);
}
void Parser::Advance() {
	++pos;
	if (pos < tokens.size()) {
		if (isDebug) {
			std::cout << std::setw(8) << TokenTypeToString(currentToken->type) << std::setw(10) << " text: " << currentToken->text;
			std::cout << std::setw(10) << " line: " << currentToken->line << '\n';
		}
		currentToken = &tokens[pos];
	}
}
Token* Parser::Consume() {
	Token* token = currentToken;
	Advance();
	return token;
}
double Parser::ParseCall() {
	double argNum = 0.0;
	if (currentToken->type != TokenType::RPAREN) {
		do {
			ExprResult arg = ParseExpression();
			if (arg.type == Type::CONST) {
				emitter.Emit4(OpCode::PUSHK,AddConst(arg.value));
			}
			else if (arg.type == Type::REG){
				emitter.Emit4(OpCode::PUSHR, arg.reg);
			}
			argNum += 1.0;
		} while (Match(TokenType::COMMA));
	}
	Expect(TokenType::RPAREN);
	return argNum;
}
void Parser::ParseIfElse() {
	Expect(TokenType::IF);
	Expect(TokenType::LPAREN);
	ExprResult cond = ParseExpression();
	Expect(TokenType::RPAREN);
	size_t jumpToElse = emitter.Emit4(OpCode::JZ, cond.reg, 0);
	ParseStatement();
	size_t jumpToEnd = 0;
	if (Match(TokenType::ELSE)) {
		jumpToEnd = emitter.Emit4(OpCode::JM, 0);
		uint32_t elseTop = emitter.GetCurrentIp();
		emitter.GetInstr(jumpToElse).b = Adduint32(elseTop);
		ParseStatement();
		uint32_t endTop = emitter.GetCurrentIp();
		emitter.GetInstr(jumpToEnd).a = Adduint32(endTop);
	}
	else {
		uint32_t endTop = emitter.GetCurrentIp();
		emitter.GetInstr(jumpToElse).b = Adduint32(endTop);
	}

}
void Parser::ParseBlock()
{
	Expect(TokenType::LBRACE);
	CurrentLocals().BeginScope();
	while (currentToken->type != TokenType::RBRACE && !IsAtEnd()) {
		ParseStatement();
	}
	CurrentLocals().EndScope();
	Expect(TokenType::RBRACE);
}
void Parser::ParseFor() {
	Expect(TokenType::FOR);

	CurrentLocals().BeginScope();

	Expect(TokenType::LPAREN);

	// Initialization
	const Token* name = Expect(TokenType::IDENT);

	Local counter =
		CurrentLocals().DefineLocal(name->text);

	Expect(TokenType::EQUAL);

	ExprResult init = ParseExpression();

	if (init.type == Type::CONST) {
		emitter.Emit4(
			OpCode::MOVK,
			counter.slot,
			AddConst(init.value)
		);
	}
	else if (init.type == Type::REG) {
		emitter.Emit4(
			OpCode::MOVR,
			counter.slot,
			init.reg
		);

		regAlloc.DeleteReg(init.reg);
	}

	Expect(TokenType::SEMICOLON);

	// Condition
	uint32_t conditionIp = emitter.GetCurrentIp();

	ExprResult cond = ParseExpression();

	size_t condJump = emitter.Emit4(
		OpCode::JZ,
		cond.reg,
		0
	);

	regAlloc.DeleteReg(cond.reg);

	// Update
	Expect(TokenType::SEMICOLON);
	CodeBuffer tempBuffer;
	emitter.BeginTemporaryBuffer(&tempBuffer);

	ExprResult update = ParseExpression();

	if (update.type == Type::REG) {
		regAlloc.DeleteReg(update.reg);
	}

	emitter.EndTemporaryBuffer();

	// Body
	Expect(TokenType::RPAREN);

	ParseStatement();

	// Update
	emitter.Append(&tempBuffer);

	emitter.Emit4(
		OpCode::JM,
		Adduint32(conditionIp)
	);

	// Exit
	uint32_t endIp = emitter.GetCurrentIp();

	emitter.GetInstr(condJump).b = Adduint32(endIp);

	CurrentLocals().EndScope();
}
std::vector<RpnItem> Parser::TokensToRPN(std::span<Token> exprTokens) {
	size_t size = exprTokens.size();
	std::vector<RpnItem> rpn;
	rpn.reserve(size);

	struct OpStackItem { RpnOp op; int prec; bool rightAssoc; bool isParen; uint16_t id; };
	std::vector<OpStackItem> opStack;
	int sp = 0;
	bool expectOperand = true;
	opStack.resize(64);
	auto flush = [&](int prec, bool rightAssoc) {
		while (sp > 0 && !opStack[sp - 1].isParen) {
			const auto& top = opStack[sp - 1];
			if ((!rightAssoc && prec <= top.prec) || (rightAssoc && prec < top.prec)) {
				rpn.push_back({ opStack[--sp].op, 0, 0.0 });
			}
			else break;
		}
		};

	for (size_t i = 0; i < size; ++i) {
		const Token& tok = exprTokens[i];
		switch (tok.type) {
		case TokenType::NUMBER:
			rpn.push_back({ RpnOp::CONST, 0, tok.value });
			expectOperand = false;
			break;

		case TokenType::IDENT:
			if (i + 1 < size && exprTokens[i + 1].type == TokenType::LPAREN) {
				RpnOp fnOp = RpnOp::SIN;
				if (tok.text == "sin") fnOp = RpnOp::SIN;
				else if (tok.text == "cos") fnOp = RpnOp::COS;
				else if (tok.text == "tan") fnOp = RpnOp::TAN;
				else if (tok.text == "exp") fnOp = RpnOp::EXP;
				else if (tok.text == "log") fnOp = RpnOp::LOG;
				else if (tok.text == "sqrt") fnOp = RpnOp::SQRT;
				else Error("Unsupported function in diff");
				uint16_t funcId;
				if (constance.GetBuiltin(tok.text, funcId)) {
					opStack[sp++] = { fnOp, +Precedense::PREC_CALL, true, false };
				}
				else {
					Error("Unsupported function");
				}
				expectOperand = true;
			}
			else {
				Local local = CurrentLocals().ResolveLocal(tok.text);
				if (local.name == "") {
					double value = 0;
					if (constance.GetConst(tok.text, value)) {
						rpn.push_back({ RpnOp::CONST,0,value });
						expectOperand = false;
						break;
					}
					Error("Undefined variable in diff");
				}
				rpn.push_back({ RpnOp::REG, local.slot, 0.0 });
				expectOperand = false;
			}
			break;
		case TokenType::DIFF: {
			i += 2; // 'diff' と '(' をスキップ
			std::span<Token> targetSpan;
			CurrentLocals().BeginScope();
			std::string funcNameStr;
			bool isFuncCall = false;
			// 1. 第1引数が登録済み関数名の場合: diff(f, x)
			if (i + 1 < size && exprTokens[i + 1].type == TokenType::COMMA &&
				functions.contains(exprTokens[i].text)) {
				const std::string_view funcName = exprTokens[i].text;
				targetSpan = std::span(tokens).subspan(functions[funcName].first, functions[funcName].second);
				const auto& function = funcTable.ResolveFunction(funcName);
				isFuncCall = true;
				++i; // 関数名を消費（次の i は ',' を指す）
			}
			// 2. 第1引数が式やネストした diff(...) の場合
			else {
				size_t startPos = i;
				int depth = 0;
				while (i < size) {
					if (exprTokens[i].type == TokenType::LPAREN) depth++;
					else if (exprTokens[i].type == TokenType::RPAREN) {
						if (depth == 0) break;
						depth--;
					}
					else if (exprTokens[i].type == TokenType::COMMA && depth == 0) {
						break;
					}
					++i;
				}
				// ★ tokens ではなく exprTokens から切り出す！
				targetSpan = exprTokens.subspan(startPos, i - startPos);
			}

			++i; // ',' をスキップ
			Token* varTok = &exprTokens[i];
			++i; // 変数名 'x' をスキップ
			if (isFuncCall) {
				const auto& function = funcTable.ResolveFunction(funcNameStr);
				for (auto& arg : function.args) {
					if (CurrentLocals().ResolveLocal(arg.name).name == "") {
						CurrentLocals().DefineLocal(arg.name);
					}
				}
			}
			// ※外側の for ループ末尾で ++i されるなら、ここで ')' 分の ++i は不要（while ループなら ++i する）
			Local targetVar = CurrentLocals().ResolveLocal(varTok->text);
			if (targetVar.name == "") {
				targetVar = CurrentLocals().DefineLocal(varTok->text);
			}

			// 1. まず第1引数を RPN に変換（中に diff があれば再帰的に解決される）
			std::vector<RpnItem> targetRpn = TokensToRPN(targetSpan);
			// 2. その RPN を微分して結果の RPN を得る！
			std::vector<RpnItem> diffRpn = DifferentiateBytecode(targetRpn, targetVar.slot);

			CurrentLocals().EndScope();

			rpn.insert(rpn.end(), diffRpn.begin(), diffRpn.end());
			expectOperand = false;
			break;
		}
		case TokenType::LPAREN:
			opStack[sp++] = { RpnOp::ADD, 0, false, true };
			expectOperand = true;
			break;

		case TokenType::RPAREN:
			while (sp > 0 && !opStack[sp - 1].isParen) {
				rpn.push_back({ opStack[--sp].op, 0, 0.0 });
			}
			if (sp == 0) Error("Mismatched paren");
			sp--; // '(' 破棄
			if (sp > 0 && opStack[sp - 1].prec == +Precedense::PREC_CALL) {
				rpn.push_back({ opStack[--sp].op, 0, 0.0 });
			}
			expectOperand = false;
			break;

		case TokenType::PLUS:
			if (!expectOperand) { flush(+Precedense::PREC_SUM, false); opStack[sp++] = { RpnOp::ADD, +Precedense::PREC_SUM, false, false }; expectOperand = true; }
			break;

		case TokenType::MINUS:
			if (expectOperand) { flush(+Precedense::PREC_UNARY, true); opStack[sp++] = { RpnOp::NEG, +Precedense::PREC_UNARY, true, false }; }
			else { flush(+Precedense::PREC_SUM, false); opStack[sp++] = { RpnOp::SUB, +Precedense::PREC_SUM, false, false }; }
			expectOperand = true;
			break;

		case TokenType::MULTI:
			flush(+Precedense::PREC_PRODUCT, false); opStack[sp++] = { RpnOp::MUL, +Precedense::PREC_PRODUCT, false, false }; expectOperand = true;
			break;

		case TokenType::DIV:
			flush(+Precedense::PREC_PRODUCT, false); opStack[sp++] = { RpnOp::DIV,  +Precedense::PREC_PRODUCT, false, false }; expectOperand = true;
			break;

		case TokenType::HAT:
			flush(+Precedense::PREC_CALL, true); opStack[sp++] = { RpnOp::POW, +Precedense::PREC_CALL, true, false }; expectOperand = true;
			break;

		default:
			Error("Invalid token in diff expression");
		}
	}
	while (sp > 0) rpn.push_back({ opStack[--sp].op, 0, 0.0 });
	return rpn;
}
namespace {
	struct ExprStr {
		std::string text;
		int prec; // この式の一番外側の演算子優先順位（数値や変数は 100）
	};
}
// RPN配列から人間が読める数式文字列を生成する（余分なカッコを自動省略）
std::string Parser::RpnToString(
	const std::vector<RpnItem>& rpn) // slot番号 -> 変数名 ("x", "y"...) の配列
{
	std::vector<ExprStr> stack;
	stack.reserve(32);

	auto pop = [&]() {
		ExprStr res = std::move(stack.back());
		stack.pop_back();
		return res;
		};

	for (const auto& item : rpn) {
		switch (item.op) {
		case RpnOp::CONST: {
			// 3.000000 ではなく "3" や "2.5" と綺麗にフォーマット
			std::ostringstream oss;
			oss << item.val;
			stack.push_back({ oss.str(), +Precedense::PREC_CALL + 1});
			break;
		}

		case RpnOp::REG: {
			const Local& local = CurrentLocals().ResolveLocalFromSlot(item.id);
			std::string name = local.name;
			stack.push_back({ name, +Precedense::PREC_CALL + 1 });
			break;
		}

		case RpnOp::NEG: {
			ExprStr u = pop();
			// 中身が + や - なら -(a + b) のようにカッコを付ける
			std::string s = (u.prec < +Precedense::PREC_UNARY) ? ("-(" + u.text + ")") : ("-" + u.text);
			stack.push_back({ s, +Precedense::PREC_UNARY });
			break;
		}

		case RpnOp::ADD:
		case RpnOp::SUB:
		case RpnOp::MUL:
		case RpnOp::DIV:
		case RpnOp::POW: {
			ExprStr r = pop();
			ExprStr l = pop();

			int prec = +Precedense::PREC_SUM;
			const char* opStr = " + ";
			bool isRightAssoc = false;

			switch (item.op) {
			case RpnOp::ADD: prec = +Precedense::PREC_SUM; opStr = " + "; break;
			case RpnOp::SUB: prec = +Precedense::PREC_SUM; opStr = " - "; break;
			case RpnOp::MUL: prec = +Precedense::PREC_PRODUCT; opStr = " * "; break;
			case RpnOp::DIV: prec = +Precedense::PREC_PRODUCT; opStr = " / "; break;
			case RpnOp::POW: prec = +Precedense::PREC_CALL; opStr = "^"; isRightAssoc = true; break;
			default: break;
			}

			// 左辺にカッコが必要か？（右結合 ^ のときは同じ優先順位でも (a^b)^c にカッコが必要）
			bool needLeftParen = isRightAssoc ? (l.prec <= prec) : (l.prec < prec);
			// 右辺にカッコが必要か？（引き算・割り算は a - (b - c) のように同じ優先順位でもカッコが必要）
			bool needRightParen = isRightAssoc ? (r.prec < prec) : (r.prec <= prec && (item.op == RpnOp::SUB || item.op == RpnOp::DIV || r.prec < prec));

			std::string leftStr = needLeftParen ? ("(" + l.text + ")") : l.text;
			std::string rightStr = needRightParen ? ("(" + r.text + ")") : r.text;

			stack.push_back({ leftStr + opStr + rightStr, prec });
			break;
		}

		case RpnOp::SIN:
		{
			ExprStr u = pop();
			stack.push_back({"sin(" + u.text + ")", +Precedense::PREC_CALL + 1});
			break;
		}
		case RpnOp::COS: 
		{
			ExprStr u = pop();
			stack.push_back({ "cos(" + u.text + ")", +Precedense::PREC_CALL + 1});
			break;
		}
		case RpnOp::TAN:
		{
			ExprStr u = pop();
			stack.push_back({ "tan(" + u.text + ")", +Precedense::PREC_CALL + 1});
			break;
		}
		case RpnOp::EXP: 
		{
			ExprStr u = pop();
			stack.push_back({ "exp(" + u.text + ")", +Precedense::PREC_CALL + 1});
			break;
		}
		case RpnOp::LOG: 
		{
			ExprStr u = pop();
			stack.push_back({ "log(" + u.text + ")", +Precedense::PREC_CALL + 1});
			break;
		}
		case RpnOp::SQRT: {
			ExprStr u = pop();
			stack.push_back({ "sqrt(" + u.text + ")", +Precedense::PREC_CALL + 1 });
			break;
		}
		default:
			break;
		}
	}
	return stack.empty() ? "0" : stack.back().text;
}

ExprResult Parser::EmitRpnToVm(const std::vector<RpnItem>& rpn) {
	std::vector<ExprResult> stack;
	stack.reserve(32);

	auto pop = [&]() {
		ExprResult res = stack.back();
		stack.pop_back();
		return res;
		};

	for (const auto& item : rpn) {
		switch (item.op) {
		case RpnOp::REG:
			stack.push_back(ExprResult(item.id));
			break;

		case RpnOp::CONST:
			stack.push_back(ExprResult(item.val));
			break;
		case RpnOp::NEG: {
			ExprResult u = pop();
			if (u.type == Type::CONST) {
				stack.push_back(ExprResult(-u.value));
			}
			else {
				uint16_t dst = regAlloc.Alloc();
				emitter.Emit4(OpCode::NEG, dst, u.reg);
				if (u.type == Type::CONST) regAlloc.DeleteReg(u.reg);
				stack.push_back(ExprResult(dst));
			}
			break;
		}
		case RpnOp::ADD:
		case RpnOp::SUB:
		case RpnOp::MUL:
		case RpnOp::DIV:
		case RpnOp::POW: {
			ExprResult r = pop();
			ExprResult l = pop();

			if (l.type == Type::CONST && r.type == Type::CONST) {
				double v = 0.0;
				if (item.op == RpnOp::ADD) v = l.value + r.value;
				else if (item.op == RpnOp::SUB) v = l.value - r.value;
				else if (item.op == RpnOp::MUL) v = l.value * r.value;
				else if (item.op == RpnOp::DIV) v = l.value / r.value;
				else if (item.op == RpnOp::POW) v = std::pow(l.value, r.value);
				stack.push_back(ExprResult(v));
				break;
			}

			uint16_t dst = regAlloc.Alloc();

			if (l.type == Type::REG && r.type == Type::REG) {
				OpCode op = (item.op == RpnOp::ADD) ? OpCode::ADDRR :
					(item.op == RpnOp::SUB) ? OpCode::SUBRR :
					(item.op == RpnOp::MUL) ? OpCode::MULRR :
					(item.op == RpnOp::DIV) ? OpCode::DIVRR : OpCode::EXPRR;
				emitter.Emit4(op, dst, l.reg, r.reg);
			}
			else if (l.type == Type::CONST && r.type == Type::REG) {
				OpCode op = (item.op == RpnOp::ADD) ? OpCode::ADDKR :
					(item.op == RpnOp::SUB) ? OpCode::SUBKR :
					(item.op == RpnOp::MUL) ? OpCode::MULKR :
					(item.op == RpnOp::DIV) ? OpCode::DIVKR : OpCode::EXPKR;
				emitter.Emit4(op, dst, AddConst(l.value), r.reg);
			}
			else {
				if (item.op == RpnOp::ADD) {
					emitter.Emit4(OpCode::ADDKR, dst, AddConst(r.value), l.reg);
				}
				else if (item.op == RpnOp::MUL) {
					emitter.Emit4(OpCode::MULKR, dst, AddConst(r.value), l.reg);
				}
				else {
					OpCode op = (item.op == RpnOp::SUB) ? OpCode::SUBRK :
						(item.op == RpnOp::DIV) ? OpCode::DIVRK : OpCode::EXPRK;
					emitter.Emit4(op, dst, l.reg, AddConst(r.value));
				}
			}

			if (l.type == Type::REG) regAlloc.DeleteReg(l.reg);
			if (r.type == Type::REG) regAlloc.DeleteReg(r.reg);

			stack.push_back(ExprResult(dst));
			break;
		}
		case RpnOp::SIN:
		case RpnOp::COS:
		case RpnOp::TAN:
		case RpnOp::LOG:
		case RpnOp::SQRT:{
			ExprResult u = pop();
			if (u.type == Type::CONST) {
				emitter.Emit4(OpCode::PUSHK, AddConst(u.value));
			}
			else {
				emitter.Emit4(OpCode::PUSHR, u.reg);
				if (u.type == Type::CONST) regAlloc.DeleteReg(u.reg);
			}
			uint16_t dst = regAlloc.Alloc();
			emitter.Emit4(OpCode::CALL_BUILTIN, dst,item.id, AddConst(1.0));
			stack.push_back(ExprResult(dst));
			break;
			
		}
		default:
			break;
		}

	}
	return stack.back();
}
namespace {
	struct Span {
		size_t fBegin, fEnd; 
		size_t dfBegin, dfEnd;
	};

	// 指定区間が「定数 val」1個だけかチェックするヘルパー
	bool isConst(const std::vector<RpnItem>& code, size_t b, size_t e, double val) {
		return (e - b == 1) && (code[b].op == RpnOp::CONST) && (code[b].val == val);
	}
}
// ★ これが DifferentiateBytecode の本体
std::vector<RpnItem> Parser::DifferentiateBytecode(
	const std::vector<RpnItem>& fCode,
	uint16_t targetVarSlot)
{
	std::vector<RpnItem> dfCode;
	dfCode.reserve(fCode.size() * 2);

	std::vector<Span> stack;
	stack.reserve(32);

	// 使い回し用の一時バッファ（ヒープ確保を減らすため）
	std::vector<RpnItem> du, dv;

	auto appendSlice = [](std::vector<RpnItem>& dst, const std::vector<RpnItem>& src, size_t b, size_t e) {
		dst.insert(dst.end(), src.begin() + b, src.begin() + e);
		};
	auto eqSlice = [](const std::vector<RpnItem>& a, size_t b1, size_t e1,
		const std::vector<RpnItem>& b, size_t b2, size_t e2) {
			return (e1 - b1 == e2 - b2) && std::equal(a.begin() + b1, a.begin() + e1, b.begin() + b2);
		};
	auto getDegree = [&](const std::vector<RpnItem>& code, size_t b, size_t e) -> double {
		double deg = 0.0;
		// スタックで各項の次数を正確に計算（sin/exp などの関数は次数 0 とする）
		double stk[32];
		int sp = 0;
		for (size_t i = b; i < e; ++i) {
			RpnOp op = code[i].op;
			if (op == RpnOp::CONST) { stk[sp++] = 0.0; }
			else if (op == RpnOp::REG) { stk[sp++] = (code[i].id == targetVarSlot) ? 1.0 : 0.0; }
			else if (op == RpnOp::MUL) { stk[sp - 2] += stk[sp - 1]; --sp; }
			else if (op == RpnOp::DIV) { stk[sp - 2] -= stk[sp - 1]; --sp; }
			else if (op == RpnOp::POW) {
				if (i > b && code[i - 1].op == RpnOp::CONST) {
					stk[sp - 2] *= code[i - 1].val; // 指数が定数なら次数を指数倍 (x^2 -> 2)
				}
				else {
					stk[sp - 2] = 0.0;              // それ以外は多項式次数 0
				}
				--sp; // ★ どんな POW でも必ず 2つ取って 1つ残す (--sp)！
			}
			else if (op == RpnOp::ADD || op == RpnOp::SUB) {
				stk[sp - 2] = std::max(stk[sp - 1], stk[sp - 2]);
				--sp;
			}
			else if (op == RpnOp::NEG) {
				// 単項マイナスは次数そのまま（何もしない）
			}
			else {
				// SIN, COS, TAN, EXP, LOG, SQRT などの単項関数は次数 0 にする
				if (sp > 0) stk[sp - 1] = 0.0;
			}
		}
		return (sp > 0) ? stk[0] : 0.0;
		};

	auto emitSmartMul = [&](std::vector<RpnItem>& code, size_t lStart) {
		// すでに [左辺] [右辺] が code の末尾に連続して積まれている前提
		// 簡潔にするため、左辺と右辺の境界を別管理せず、よく出る「(c * x) * x -> c * x^2」と「x * x -> x^2」を検出
		size_t len = code.size() - lStart;
		// パターン1: [u, u] (長さ2) -> [u, 2, POW]
		if (len == 2 && code[lStart].op == RpnOp::REG && code[lStart + 1].op == RpnOp::REG &&
			code[lStart].id == code[lStart + 1].id) {
			code.pop_back();
			code.push_back({ RpnOp::CONST, 0, 2.0});
			code.push_back({ RpnOp::POW, 0, 0.0});
			return;
		}
		// パターン1: [c1, c2] (長さ2) -> [c1 * c2]
		if (len == 2 && code[lStart].op == RpnOp::CONST && code[lStart + 1].op == RpnOp::CONST) {
			code[lStart].val *= code[lStart + 1].val;
			code.pop_back();
			return;
		}
		// パターン c1 * (c2 * u) -> (c1 * c2) * u  [長さ4以上: 例 2 * (2 * x) -> 4 * x]
		if (len >= 4 && code[lStart].op == RpnOp::CONST && code[lStart + 1].op == RpnOp::CONST &&
			code.back().op == RpnOp::MUL) {
			code[lStart].val *= code[lStart + 1].val;      // c1 に c2 を掛ける (2 * 2 = 4)
			code.erase(code.begin() + lStart + 1);         // c2 を消す -> [4, u, MUL] が残る！
			return;
		}
		// パターン: (c / u) * u -> c  [長さ4: 例 (1 / x) * x -> 1]
		if (len == 4 && code[lStart].op == RpnOp::CONST && code[lStart + 2].op == RpnOp::DIV &&
			code[lStart + 1].op == RpnOp::REG && code[lStart + 3].op == RpnOp::REG &&
			code[lStart + 1].id == code[lStart + 3].id) {
			code.resize(lStart + 1); // 先頭の定数 c だけ残す
			return;
		}
		// パターン2: [c, u, MUL, u] (長さ4) -> [c, u, 2, POW, MUL]
		if (len == 4 && code[lStart].op == RpnOp::CONST && code[lStart + 2].op == RpnOp::MUL &&
			code[lStart + 1].op == RpnOp::REG && code[lStart + 3].op == RpnOp::REG &&
			code[lStart + 1].id == code[lStart + 3].id) {
			RpnItem var = code[lStart + 1];
			code.resize(lStart + 1); // [c] だけ残す
			code.push_back(var);
			code.push_back({ RpnOp::CONST, 0, 2.0});
			code.push_back({ RpnOp::POW, 0, 0.0});
			code.push_back({ RpnOp::MUL, 0, 0.0});
			return;
		}
		// パターン3: [c, u, p, POW, MUL, u] (長さ6) -> [c, u, p+1, POW, MUL]
		if (len == 6 && code[lStart].op == RpnOp::CONST && code[lStart + 2].op == RpnOp::CONST &&
			code[lStart + 3].op == RpnOp::POW && code[lStart + 4].op == RpnOp::MUL &&
			code[lStart + 1].op == RpnOp::REG && code[lStart + 5].op == RpnOp::REG &&
			code[lStart + 1].id == code[lStart + 5].id) {
			code[lStart + 2].val += 1.0;
			code.pop_back(); // 末尾の u を消す
			return;
		}
		// パターン4: [c, u, DIV, u, MUL] (長さ5) -> [c]
		if (len == 5 && code[lStart].op == RpnOp::CONST && code[lStart + 2].op == RpnOp::DIV &&
			code[lStart + 4].op == RpnOp::MUL &&
			code[lStart + 1].op == RpnOp::REG && code[lStart + 3].op == RpnOp::REG &&
			code[lStart + 1].id == code[lStart + 3].id) {
			code.resize(lStart + 1);
			code[lStart].val = 1.0;
			return;
		}
		code.push_back({ RpnOp::MUL, 0, 0.0});
		};
	auto emitSmartDiv = [&](std::vector<RpnItem>& code, size_t lStart) {
		// すでに [左辺] [右辺] が code の末尾に連続して積まれている前提
		// 簡潔にするため、左辺と右辺の境界を別管理せず、よく出る「(c * x) * x -> c * x^2」と「x * x -> x^2」を検出
		size_t len = code.size() - lStart;
		// パターン1: [u, u] (長さ2) -> [1]
		if (len == 2 && code[lStart].op == RpnOp::REG && code[lStart + 1].op == RpnOp::REG &&
			code[lStart].id == code[lStart + 1].id) {
			code.pop_back();
			code.pop_back();
			code.push_back({ RpnOp::CONST, 0, 1.0 });
			return;
		}
		// パターン2: [c, u, /, u] (長さ4) -> [c]
		if (len == 4 && code[lStart].op == RpnOp::CONST && code[lStart + 2].op == RpnOp::DIV &&
			code[lStart + 1].op == RpnOp::REG && code[lStart + 3].op == RpnOp::REG &&
			code[lStart + 1].id == code[lStart + 3].id) {
			RpnItem var = code[lStart + 1];
			code.resize(lStart + 1); // [c] だけ残す
			return;
		}
		// パターン3: [c, u, p, ^, /, u] (長さ6) -> [c, u, p-1, POW, DIV]
		if (len == 6 && code[lStart].op == RpnOp::CONST && code[lStart + 2].op == RpnOp::CONST &&
			code[lStart + 3].op == RpnOp::POW && code[lStart + 4].op == RpnOp::MUL &&
			code[lStart + 1].op == RpnOp::REG && code[lStart + 5].op == RpnOp::REG &&
			code[lStart + 1].id == code[lStart + 5].id) {
			code[lStart + 2].val -= 1.0;
			code.pop_back(); // 末尾の u を消す
			return;
		}
		code.push_back({ RpnOp::DIV, 0, 0.0 });
		};
	// ★ 賢い ADD 発行： x + x -> 2*x や (2*x^2) + (x^2) -> 3*x^2 をその場でまとめる
	auto emitSmartAdd = [&](std::vector<RpnItem>& code, size_t lStart, size_t rStart) {
		size_t lLen = rStart - lStart;
		size_t rLen = code.size() - rStart;
		if (lLen == 1 && rLen == 1 &&
			code[lStart].op == RpnOp::CONST && code[rStart].op == RpnOp::CONST) {
			code[lStart].val += code[rStart].val;
			code.pop_back();
			return;
		}
		if (lLen == 1 && code[lStart].op == RpnOp::CONST && code[lStart].val == 0.0) {
			code.erase(code.begin() + lStart); // 先頭の 0 だけを消せば右辺がそのまま残る！
			return;
		}

		// 2. 右辺が 0 の場合 (左辺 + 0 -> 左辺)
		if (rLen == 1 && code[rStart].op == RpnOp::CONST && code[rStart].val == 0.0) {
			code.pop_back(); // 末尾の 0 だけを消せば左辺がそのまま残る！
			return;
		}
		// パターン1: 全く同じ式 u + u -> 2 * u
		if (eqSlice(code, lStart, rStart, code, rStart, code.size())) {
			code[lStart] = { RpnOp::CONST, 0, 2.0 };
			code.push_back({ RpnOp::MUL, 0, 0.0});
			return;
		}
		// パターン2: (c * u) + u -> (c + 1) * u
		if (lLen >= 3 && code[lStart].op == RpnOp::CONST && code[rStart - 1].op == RpnOp::MUL &&
			eqSlice(code, lStart + 1, rStart - 1, code, rStart, code.size())) {

			code[lStart].val += 1.0;

			// 係数が 0 になった場合は式全体を 0 に簡約する (-1*u + u -> 0)
			if (std::abs(code[lStart].val) < 1e-12) {
				code.resize(lStart + 1);
				code[lStart].val = 0.0;
			}
			else {
				code.resize(rStart);
			}
			return;
		}
		// パターン3: u + (c * u) -> (c + 1) * u
		if (rLen >= 3 && code[rStart].op == RpnOp::CONST && code.back().op == RpnOp::MUL &&
			eqSlice(code, lStart, rStart, code, rStart + 1, code.size() - 1)) {
			code[rStart].val += 1.0;
			code.erase(code.begin() + lStart, code.begin() + rStart);
			return;
		}
		// パターン4: (c1 * u) + (c2 * u) -> (c1 + c2) * u
		if (lLen >= 3 && rLen >= 3 && code[lStart].op == RpnOp::CONST && code[rStart].op == RpnOp::CONST &&
			code[rStart - 1].op == RpnOp::MUL && code.back().op == RpnOp::MUL &&
			eqSlice(code, lStart + 1, rStart - 1, code, rStart + 1, code.size() - 1)) {
			code[lStart].val += code[rStart].val;
			code.resize(rStart);
			return;
		}
		code.push_back({ RpnOp::ADD, 0, 0.0});
		};
	auto emitSmartSub = [&](std::vector<RpnItem>& code, size_t lStart, size_t rStart) {
		size_t lLen = rStart - lStart;
		size_t rLen = code.size() - rStart;
		if (lLen == 1 && rLen == 1 &&
			code[lStart].op == RpnOp::CONST && code[rStart].op == RpnOp::CONST) {
			code[lStart].val -= code[rStart].val;
			code.pop_back();
			return;
		}
		if (lLen == 1 && code[lStart].op == RpnOp::CONST && code[lStart].val == 0.0) {
			code.erase(code.begin() + lStart); // 先頭の 0 だけを消せば右辺がそのまま残る！
			return;
		}

		// 2. 右辺が 0 の場合 (左辺 + 0 -> 左辺)
		if (rLen == 1 && code[rStart].op == RpnOp::CONST && code[rStart].val == 0.0) {
			code.pop_back(); // 末尾の 0 だけを消せば左辺がそのまま残る！
			return;
		}
		// パターン1: 全く同じ式 u - u -> 0
		if (eqSlice(code, lStart, rStart, code, rStart, code.size())) {
			code.resize(lStart); // 右辺を消す
			code.push_back({ RpnOp::CONST, 0, 0.0 });
			return;
		}
		// パターン2: [c,u,*,u,-] -> [c - 1,u,*]
		if (lLen >= 3 && code[lStart].op == RpnOp::CONST && code[rStart - 1].op == RpnOp::MUL &&
			eqSlice(code, lStart + 1, rStart - 1, code, rStart, code.size())) {
			code[lStart].val -= 1.0;
			code.resize(rStart);
			return;
		}
		// パターン3: [ u, c, u, *, - ] -> [1 - c,u,*]
		if (rLen >= 3 && code[rStart].op == RpnOp::CONST && code.back().op == RpnOp::MUL &&
			eqSlice(code, lStart, rStart, code, rStart + 1, code.size() - 1)) {
			code.resize(rStart);
			code[rStart].val = 1 - code[rStart].val;
			return;
		}
		// パターン4: (c1 * u) - (c2 * u) -> (c1 - c2) * u
		if (lLen >= 3 && rLen >= 3 && code[lStart].op == RpnOp::CONST && code[rStart].op == RpnOp::CONST &&
			code[rStart - 1].op == RpnOp::MUL && code.back().op == RpnOp::MUL &&
			eqSlice(code, lStart + 1, rStart - 1, code, rStart + 1, code.size() - 1)) {
			code[lStart].val -= code[rStart].val;
			code.resize(rStart);
			return;
		}
		code.push_back({ RpnOp::SUB, 0, 0.0 });
		};
	for (size_t i = 0; i < fCode.size(); ++i) {
		const auto& inst = fCode[i];

		switch (inst.op) {
		case RpnOp::CONST: {
			// 定数の微分: d(c)/dx = 0
			size_t dStart = dfCode.size();
			dfCode.push_back({ RpnOp::CONST, 0, 0.0 });
			stack.push_back({ i, i + 1, dStart, dfCode.size() });
			break;
		}

		case RpnOp::REG: {
			// 変数の微分: 対象変数なら 1、他の変数なら 0
			size_t dStart = dfCode.size();
			double d = (inst.id == targetVarSlot) ? 1.0 : 0.0;
			dfCode.push_back({ RpnOp::CONST, 0, d });
			stack.push_back({ i, i + 1, dStart, dfCode.size() });
			break;
		}

		case RpnOp::NEG: {
			// 符号反転: d(-u)/dx = -du/dx
			Span u = stack.back(); stack.pop_back();
			if (!isConst(dfCode, u.dfBegin, u.dfEnd, 0.0)) {
				dfCode.push_back({ RpnOp::NEG, 0, 0.0 });
			}
			stack.push_back({ u.fBegin, i + 1, u.dfBegin, dfCode.size() });
			break;
		}

		case RpnOp::ADD: {
			Span r = stack.back(); stack.pop_back();
			Span l = stack.back(); stack.pop_back();
			emitSmartAdd(dfCode, l.dfBegin, r.dfBegin);
			stack.push_back({ l.fBegin, i + 1, l.dfBegin, dfCode.size() });
			break;
		}
		case RpnOp::SUB: {
			Span r = stack.back(); stack.pop_back();
			Span l = stack.back(); stack.pop_back();
			emitSmartSub(dfCode, l.dfBegin, r.dfBegin);
			stack.push_back({ l.fBegin, i + 1, l.dfBegin, dfCode.size() });
			break;
		}

		case RpnOp::MUL: {
			// 積の微分: d(u * v) = du * v + u * dv
			Span r = stack.back(); stack.pop_back();
			Span l = stack.back(); stack.pop_back();

			du.assign(dfCode.begin() + l.dfBegin, dfCode.begin() + l.dfEnd);
			dv.assign(dfCode.begin() + r.dfBegin, dfCode.begin() + r.dfEnd);
			dfCode.resize(l.dfBegin);

			bool duZero = isConst(du, 0, du.size(), 0.0);
			bool dvZero = isConst(dv, 0, dv.size(), 0.0);

			if (duZero && dvZero) {
				dfCode.push_back({ RpnOp::CONST, 0, 0.0 });
			}
			else {
				size_t term1Start = dfCode.size(); // ★ 第1項 (du * v) の開始位置を記録
				if (!duZero) {
					if (isConst(du, 0, du.size(), 1.0)) {
						appendSlice(dfCode, fCode, r.fBegin, r.fEnd); // 1 * v -> v
					}
					else {
						dfCode.insert(dfCode.end(), du.begin(), du.end());
						appendSlice(dfCode, fCode, r.fBegin, r.fEnd);
						emitSmartMul(dfCode, term1Start); // ★ 通常の MUL の代わりに smartMul
					}
				}

				size_t term2Start = dfCode.size(); // ★ 第2項 (u * dv) の開始位置を記録
				if (!dvZero) {
					if (isConst(dv, 0, dv.size(), 1.0)) {
						appendSlice(dfCode, fCode, l.fBegin, l.fEnd); // u * 1 -> u
					}
					else {
						appendSlice(dfCode, fCode, l.fBegin, l.fEnd);
						dfCode.insert(dfCode.end(), dv.begin(), dv.end());
						emitSmartMul(dfCode, term2Start); // ★ 通常の MUL の代わりに smartMul
					}
				}

				if (!duZero && !dvZero) {
					emitSmartAdd(dfCode, term1Start, term2Start); // ★ 通常の ADD の代わりに smartAdd
				}
			}
			stack.push_back({ l.fBegin, i + 1, l.dfBegin, dfCode.size() });
			break;
		}
		case RpnOp::DIV: {
			// 商の微分: d(u / v) = (du * v - u * dv) / dv^2
			Span r = stack.back(); stack.pop_back();
			Span l = stack.back(); stack.pop_back();

			du.assign(dfCode.begin() + l.dfBegin, dfCode.begin() + l.dfEnd);
			dv.assign(dfCode.begin() + r.dfBegin, dfCode.begin() + r.dfEnd);
			dfCode.resize(l.dfBegin);

			bool duZero = isConst(du, 0, du.size(), 0.0);
			bool dvZero = isConst(dv, 0, dv.size(), 0.0);

			if (duZero && dvZero) {
				dfCode.push_back({ RpnOp::CONST, 0, 0.0 });
			}
			else if (dvZero) {
				size_t divStart = dfCode.size();
				dfCode.insert(dfCode.end(), du.begin(), du.end());
				appendSlice(dfCode, fCode, r.fBegin, r.fEnd); // c
				emitSmartDiv(dfCode, divStart);
			}
			else {
				size_t numerStart = dfCode.size();
				size_t term1Start = dfCode.size(); // ★ 第1項 (du * v) の開始位置を記録
				if (!duZero) {
					if (isConst(du, 0, du.size(), 1.0)) {
						appendSlice(dfCode, fCode, r.fBegin, r.fEnd); // 1 * v -> v
					}
					else {
						dfCode.insert(dfCode.end(), du.begin(), du.end());
						appendSlice(dfCode, fCode, r.fBegin, r.fEnd);
						emitSmartMul(dfCode, term1Start); // ★ 通常の MUL の代わりに smartMul
					}
				}

				size_t term2Start = dfCode.size(); // ★ 第2項 (u * dv) の開始位置を記録
				if (!dvZero) {
					if (isConst(dv, 0, dv.size(), 1.0)) {
						appendSlice(dfCode, fCode, l.fBegin, l.fEnd); // u * 1 -> u
					}
					else {
						appendSlice(dfCode, fCode, l.fBegin, l.fEnd);
						dfCode.insert(dfCode.end(), dv.begin(), dv.end());
						emitSmartMul(dfCode, term2Start); // ★ 通常の MUL の代わりに smartMul
					}
				}
				if (!duZero && !dvZero) {
					emitSmartSub(dfCode, term1Start, term2Start); // du*v - u*dv
				}
				else if (duZero) {
					dfCode.push_back({ RpnOp::NEG, 0, 0.0}); // ★ 0 - u*dv -> -(u*dv)
				}
				size_t denomStart = dfCode.size();
				appendSlice(dfCode, fCode, r.fBegin, r.fEnd);
				appendSlice(dfCode, fCode, r.fBegin, r.fEnd);
				emitSmartMul(dfCode, denomStart);

				emitSmartDiv(dfCode, numerStart);
			}
			stack.push_back({ l.fBegin, i + 1, l.dfBegin, dfCode.size() });
			break;
		}
		case RpnOp::POW: {
			// べき乗の微分: d(u ^ n) = n * u^(n-1) * du （nが定数の場合）
			Span r = stack.back(); stack.pop_back();
			Span l = stack.back(); stack.pop_back();

			du.assign(dfCode.begin() + l.dfBegin, dfCode.begin() + l.dfEnd);
			dfCode.resize(l.dfBegin);

			if (isConst(du, 0, du.size(), 0.0)) {
				dfCode.push_back({ RpnOp::CONST, 0, 0.0 });
			}
			else if (r.fEnd - r.fBegin == 1 && fCode[r.fBegin].op == RpnOp::CONST) {
				double n = fCode[r.fBegin].val;
				if (n == 0.0) {
					dfCode.push_back({ RpnOp::CONST, 0, 0.0 });
				}
				else if (n == 1.0) {
					dfCode.insert(dfCode.end(), du.begin(), du.end());
				}
				else {
					dfCode.push_back({ RpnOp::CONST, 0, n });
					appendSlice(dfCode, fCode, l.fBegin, l.fEnd);
					if (n - 1.0 != 1.0) {
						dfCode.push_back({ RpnOp::CONST, 0, n - 1.0 });
						dfCode.push_back({ RpnOp::POW, 0, 0.0 });
					}
					dfCode.push_back({ RpnOp::MUL, 0, 0.0 });

					if (!isConst(du, 0, du.size(), 1.0)) {
						dfCode.insert(dfCode.end(), du.begin(), du.end());
						dfCode.push_back({ RpnOp::MUL, 0, 0.0 });
					}
				}
			}
			stack.push_back({ l.fBegin, i + 1, l.dfBegin, dfCode.size() });
			break;
		}

		case RpnOp::SIN: {
			Span u = stack.back(); stack.pop_back();
			if (!isConst(dfCode, u.dfBegin, u.dfEnd, 0.0)) {
				du.assign(dfCode.begin() + u.dfBegin, dfCode.begin() + u.dfEnd);
				dfCode.resize(u.dfBegin);
				appendSlice(dfCode, fCode, u.fBegin, u.fEnd);
				uint16_t funcId;
				dfCode.push_back({ RpnOp::COS,constance.GetBuiltin("cos",funcId), 0.0 });
				if (!isConst(du, 0, du.size(), 1.0)) {
					dfCode.insert(dfCode.end(), du.begin(), du.end());
					dfCode.push_back({ RpnOp::MUL, 0, 0.0 });
				}
			}
			stack.push_back({ u.fBegin, i + 1, u.dfBegin, dfCode.size() });
			break;
		}
		case RpnOp::COS: {
			Span u = stack.back(); stack.pop_back();
			if (!isConst(dfCode, u.dfBegin, u.dfEnd, 0.0)) {
				du.assign(dfCode.begin() + u.dfBegin, dfCode.begin() + u.dfEnd);
				dfCode.resize(u.dfBegin);
				appendSlice(dfCode, fCode, u.fBegin, u.fEnd);
				uint16_t funcId;
				dfCode.push_back({ RpnOp::SIN,constance.GetBuiltin("sin",funcId), 0.0 });
				dfCode.push_back({ RpnOp::NEG, 0, 0.0 });
				if (!isConst(du, 0, du.size(), 1.0)) {
					dfCode.insert(dfCode.end(), du.begin(), du.end());
					dfCode.push_back({ RpnOp::MUL, 0, 0.0 });
				}
			}
			stack.push_back({ u.fBegin, i + 1, u.dfBegin, dfCode.size() });
			break;
		}
		case RpnOp::TAN: {
			Span u = stack.back(); stack.pop_back();
			if (!isConst(dfCode, u.dfBegin, u.dfEnd, 0.0)) {
				du.assign(dfCode.begin() + u.dfBegin, dfCode.begin() + u.dfEnd);
				dfCode.resize(u.dfBegin);
				// ★ 余分な appendSlice は削除！

				// 分子: du
				dfCode.insert(dfCode.end(), du.begin(), du.end());

				// 分母: cos(u)^2
				uint16_t funcId;
				appendSlice(dfCode, fCode, u.fBegin, u.fEnd);
				dfCode.push_back({ RpnOp::COS, constance.GetBuiltin("cos", funcId), 0.0 });
				dfCode.push_back({ RpnOp::CONST, 0, 2.0 });
				dfCode.push_back({ RpnOp::POW, 0, 0.0 });

				// 分子 / 分母
				dfCode.push_back({ RpnOp::DIV, 0, 0.0 });
			}
			stack.push_back({ u.fBegin, i + 1, u.dfBegin, dfCode.size() });
			break;
		}
		case RpnOp::SQRT: {
			Span u = stack.back(); stack.pop_back();
			if (!isConst(dfCode, u.dfBegin, u.dfEnd, 0.0)) {
				du.assign(dfCode.begin() + u.dfBegin, dfCode.begin() + u.dfEnd);
				dfCode.resize(u.dfBegin);
				// ★ 余分な appendSlice は削除！

				// 1. 分子: -1 * du (du == 1 なら -1 だけ)
				if (isConst(du, 0, du.size(), 1.0)) {
					dfCode.push_back({ RpnOp::CONST, 0, -1.0 });
				}
				else {
					dfCode.push_back({ RpnOp::CONST, 0, -1.0 });
					dfCode.insert(dfCode.end(), du.begin(), du.end());
					dfCode.push_back({ RpnOp::MUL, 0, 0.0 });
				}

				// 2. 分母: 2 * sqrt(u) (du の有無にかかわらず必ず 2.0 を積む！)
				dfCode.push_back({ RpnOp::CONST, 0, 2.0 });
				appendSlice(dfCode, fCode, u.fBegin, u.fEnd);
				dfCode.push_back({ RpnOp::SQRT, 0, 0.0 });
				dfCode.push_back({ RpnOp::MUL, 0, 0.0 });

				// 3. 分子 / 分母
				dfCode.push_back({ RpnOp::DIV, 0, 0.0 });
			}
			stack.push_back({ u.fBegin, i + 1, u.dfBegin, dfCode.size() });
			break;
		}

		case RpnOp::EXP: {
			Span u = stack.back(); stack.pop_back();
			if (!isConst(dfCode, u.dfBegin, u.dfEnd, 0.0)) {
				du.assign(dfCode.begin() + u.dfBegin, dfCode.begin() + u.dfEnd);
				dfCode.resize(u.dfBegin);
				appendSlice(dfCode, fCode, u.fBegin, u.fEnd);
				uint16_t funcId;
				dfCode.push_back({ RpnOp::EXP,constance.GetBuiltin("exp",funcId), 0.0 });
				if (!isConst(du, 0, du.size(), 1.0)) {
					dfCode.insert(dfCode.end(), du.begin(), du.end());
					dfCode.push_back({ RpnOp::MUL, 0, 0.0 });
				}
			}
			stack.push_back({ u.fBegin, i + 1, u.dfBegin, dfCode.size() });
			break;
		}
		case RpnOp::LOG: {
			Span u = stack.back(); stack.pop_back();
			if (!isConst(dfCode, u.dfBegin, u.dfEnd, 0.0)) {
				du.assign(dfCode.begin() + u.dfBegin, dfCode.begin() + u.dfEnd);
				dfCode.resize(u.dfBegin);
				appendSlice(dfCode, fCode, u.fBegin, u.fEnd);
				uint16_t funcId;
				dfCode.push_back({ RpnOp::CONST, 0, 1.0 });
				appendSlice(dfCode, fCode, u.fBegin, u.fEnd);
				dfCode.push_back({ RpnOp::DIV, 0, 0.0 });
				if (!isConst(du, 0, du.size(), 1.0)) {
					dfCode.insert(dfCode.end(), du.begin(), du.end());
					dfCode.push_back({ RpnOp::MUL, 0, 0.0 });
				}
			}
			stack.push_back({ u.fBegin, i + 1, u.dfBegin, dfCode.size() });
			break;
		}
		default:
			break;
		}
	}

	// 各命令の「部分式の開始位置」を1パスで記録
	// 1. 各命令の部分式開始位置を記録
	std::vector<size_t> start(dfCode.size()), stk;
	for (size_t i = 0; i < dfCode.size(); ++i) {
		RpnOp op = dfCode[i].op;
		if (op == RpnOp::CONST || op == RpnOp::REG) {
			start[i] = i; stk.push_back(i);
		}
		else if (op == RpnOp::ADD || op == RpnOp::SUB || op == RpnOp::MUL || op == RpnOp::DIV || op == RpnOp::POW) {
			stk.pop_back();
			start[i] = start[stk.back()];
			stk.back() = i;
		}
		else {
			start[i] = start[stk.back()];
			stk.back() = i;
		}
	}

	// 2. ADD チェーンを項ごとに分解
// 2. ADD チェーンを左右両方とも完全にバラして項ごとに分解
	struct Slice { double deg; size_t b, e; };
	std::vector<Slice> terms;

	// 処理待ちの区間スタック（再帰ゼロ）
	std::vector<std::pair<size_t, size_t>> ranges = { {0, dfCode.size()} };
	while (!ranges.empty()) {
		auto [b, e] = ranges.back();
		ranges.pop_back();
		if (e - b >= 3 && dfCode[e - 1].op == RpnOp::ADD) {
			size_t mid = start[e - 2]; // 右辺の開始位置
			// 左辺と右辺の両方をさらに分解リストへ積む（右辺を先に積むと左から順に処理される）
			ranges.push_back({ mid, e - 1 });
			ranges.push_back({ b, mid });
		}
		else {
			terms.push_back({ getDegree(dfCode, b, e), b, e });
		}
	}


	// 3. 降順にソート（x^2 -> x -> 定数/exp(x)）
	std::stable_sort(terms.begin(), terms.end(), [](const Slice& a, const Slice& b) {
		return a.deg > b.deg;
		});

	struct MergedTerm { double coeff; size_t uBegin, uEnd; bool isConstOnly; };
	std::vector<MergedTerm> merged;

	for (const auto& t : terms) {
		double c = 1.0;
		size_t uB = t.b, uE = t.e;
		bool constOnly = false;

		if (t.e - t.b == 1 && dfCode[t.b].op == RpnOp::CONST) {
			c = dfCode[t.b].val;
			constOnly = true;
		}
		else if (t.e - t.b >= 3 && dfCode[t.b].op == RpnOp::CONST && dfCode[t.e - 1].op == RpnOp::MUL) {
			c = dfCode[t.b].val;
			uB = t.b + 1;
			uE = t.e - 1;
		}

		// 直前の項と同じベース式なら係数を足すだけ！
		if (!merged.empty() && merged.back().isConstOnly == constOnly &&
			(constOnly || eqSlice(dfCode, merged.back().uBegin, merged.back().uEnd, dfCode, uB, uE))) {
			merged.back().coeff += c;
		}
		else {
			merged.push_back({ c, uB, uE, constOnly });
		}
	}

	// 4. 合算済みの項を順に RPN に書き出す（1項目から順に ADD でつなぐだけ）
	std::vector<RpnItem> optCode;
	optCode.reserve(dfCode.size());
	bool first = true;

	for (const auto& m : merged) {
		if (std::abs(m.coeff) < 1e-12) continue;

		if (m.isConstOnly) {
			optCode.push_back({ RpnOp::CONST, 0, m.coeff });
		}
		else if (m.coeff == 1.0) {
			optCode.insert(optCode.end(), dfCode.begin() + m.uBegin, dfCode.begin() + m.uEnd);
		}
		else {
			optCode.push_back({ RpnOp::CONST, 0, m.coeff });
			optCode.insert(optCode.end(), dfCode.begin() + m.uBegin, dfCode.begin() + m.uEnd);
			optCode.push_back({ RpnOp::MUL, 0, 0.0 });
		}

		if (!first) optCode.push_back({ RpnOp::ADD, 0, 0.0 });
		first = false;
	}
	return optCode.empty() ? std::vector<RpnItem>{{ RpnOp::CONST, 0, 0.0 }} : optCode;

}

ExprResult Parser::NudDiff() {
	Expect(TokenType::DIFF);
	Expect(TokenType::LPAREN);

	// ★ 1. まず最初に新しいスコープを開始する（関数の引数定義が外に漏れないようにする！）
	CurrentLocals().BeginScope();

	std::span<Token> targetSpan;
	std::string funcNameStr;
	bool isFuncCall = false;

	// パターンA: diff(f, x) のように定義済み関数名が渡された場合
	if (Peek()->type == TokenType::COMMA && functions.contains(currentToken->text)) {
		Token* funcName = Expect(TokenType::IDENT);
		funcNameStr = funcName->text;
		targetSpan = std::span(tokens).subspan(functions[funcNameStr].first, functions[funcNameStr].second);
		isFuncCall = true;
	}
	// パターンB: diff(x^2 + sin(x), x) のように直接数式が書かれた場合
	else {
		size_t startPos = pos;
		int depth = 0;
		while (!IsAtEnd()) {
			if (currentToken->type == TokenType::LPAREN) depth++;
			else if (currentToken->type == TokenType::RPAREN) {
				if (depth == 0) break;
				depth--;
			}
			else if (currentToken->type == TokenType::COMMA && depth == 0) {
				break;
			}
			Advance();
		}
		targetSpan = std::span(tokens).subspan(startPos, pos - startPos);
	}

	Expect(TokenType::COMMA);
	Token* varTok = Expect(TokenType::IDENT);
	Expect(TokenType::RPAREN);

	// ★ 2. 関数の引数を登録する「前」に、すでに外側のスコープで変数が定義されているか判定！

	// ★ 3. パターンAだった場合、ここで関数の引数 (x, y) をローカル変数として登録する
	if (isFuncCall) {
		const auto& function = funcTable.ResolveFunction(funcNameStr);
		for (auto& arg : function.args) {
			if (CurrentLocals().ResolveLocal(arg.name).name == "") {
				CurrentLocals().DefineLocal(arg.name);
			}
		}
	}
	bool isReturnString = false;
	Local targetVar = CurrentLocals().ResolveLocal(varTok->text);
	// ★ 4. 微分対象変数 (varTok) のスロットを確定させる（未定義ならここで登録）
	if (targetVar.name == "") {
		targetVar = CurrentLocals().DefineLocal(varTok->text);
		isReturnString = true;
	}

	// 1. トークン列を RPN に変換（ASTなし）
	std::vector<RpnItem> rpn = TokensToRPN(targetSpan);

	// 2. RPN 上で超高速記号微分＆簡約化
	std::vector<RpnItem> diffRpn = DifferentiateBytecode(rpn, targetVar.slot);
	if (isReturnString) {
		uint16_t strIdx = AddString(RpnToString(diffRpn));
		ExprResult result{ ExprResult::strTag, strIdx };
		CurrentLocals().EndScope();
		return result;
	}
	else {
		CurrentLocals().EndScope();
		return EmitRpnToVm(diffRpn);
	}

}
uint16_t Parser::AddConst(double value) {
	size_t idx = prog.doubleTable.size();
	for (int i = 0; i < idx; ++i) {
		if (value == prog.doubleTable[i]) return i;
	}
	prog.doubleTable.push_back(value);
	return static_cast<uint16_t>(idx);
}
uint16_t Parser::Adduint32(uint32_t value) {
	size_t idx = prog.uint32Table.size();
	for (int i = 0; i < idx; ++i) {
		if (value == prog.uint32Table[i]) return i;
	}
	prog.uint32Table.push_back(value);
	return static_cast<uint16_t>(idx);
}
uint16_t Parser::AddString(std::string_view str) {
	size_t idx = prog.stringTable.size();
	for (int i = 0; i < idx; ++i) {
		if (str == prog.stringTable[i]) return i;
	}
	prog.stringTable.push_back(std::string(str));
	return static_cast<uint16_t>(idx);
}
Token* Parser::Expect(TokenType type) {
	if (currentToken->type == type) {
		Token* before = currentToken;
		Advance();
		return before;
	}
	std::string msg = TokenTypeToString(currentToken->type) + " is not " + TokenTypeToString(type);
	Error(msg);
	return nullptr;
}
ExprResult Parser::NudInc() {
	Expect(TokenType::PLUS_PLUS);
	Token* name = Expect(TokenType::IDENT);
	Local var = CurrentLocals().ResolveLocal(name->text);
	uint16_t dst = regAlloc.Alloc();
	emitter.Emit4(OpCode::INC, dst, var.slot, 0);
	return ExprResult(dst);
}
ExprResult Parser::NudDec() {
	Expect(TokenType::MINUS_MINUS);
	Token* name = Expect(TokenType::IDENT);
	Local var = CurrentLocals().ResolveLocal(name->text);
	uint16_t dst = regAlloc.Alloc();
	emitter.Emit4(OpCode::DEC, dst, var.slot, 0);
	return ExprResult(dst);
}
ExprResult Parser::NudIdent() {
	Token* token = Expect(TokenType::IDENT);
	Local local = CurrentLocals().ResolveLocal(token->text);
	if (local.name != "") {
		return ExprResult(local.slot);
	}
	double value = 0;
	if (constance.GetConst(token->text, value)) {
		return ExprResult(value);
	}
	return ExprResult();
}
ExprResult Parser::NudNumber()
{
	Token* token = Expect(TokenType::NUMBER);
	return ExprResult(token->value);
}
ExprResult Parser::NudParen() {
	Expect(TokenType::LPAREN);
	ExprResult expression = ParseExpression();
	Expect(TokenType::RPAREN);
	return expression;
}
ExprResult Parser::NudMinus() {
	Expect(TokenType::MINUS);
	ExprResult right = ParseExpression(+Precedense::PREC_UNARY);
	if (right.type == Type::CONST) {
		right.value = -right.value;
		return right;
	}
	else if (right.type == Type::REG){
		uint16_t dst = regAlloc.Alloc();
		emitter.Emit4(OpCode::NEG,dst, right.reg);
		regAlloc.DeleteReg(right.reg);
		return dst;
	}
	return right;
}
ExprResult Parser::NudNot() {
	Expect(TokenType::NOT);
	ExprResult right = ParseExpression(+Precedense::PREC_UNARY);
	if (right.type == Type::CONST) {
		right.value = (std::abs(right.value) < 1e-14) ? 1.0 : 0.0;
		return right;
	}
	else if (right.type == Type::REG) {
		uint16_t dst = regAlloc.Alloc();
		emitter.Emit4(OpCode::NEG, dst, right.reg);
		regAlloc.DeleteReg(right.reg);
		return ExprResult(dst);
	}
	return right;
}
ExprResult Parser::LedFact(ExprResult left) {
	Expect(TokenType::NOT);
	if (left.type == Type::CONST) {
		left.value = MathUtils::FastFactDouble(static_cast<int>(left.value));
		return left;
	}
	else if (left.type == Type::REG) {
		uint16_t dst = regAlloc.Alloc();
		emitter.Emit4(OpCode::FACTR, dst, left.reg);
		regAlloc.DeleteReg(left.reg);
		return ExprResult(dst);
	}
	return left;
}
ExprResult Parser::LedInc(ExprResult left) {
	Expect(TokenType::PLUS_PLUS);
	uint16_t dst = regAlloc.Alloc();
	emitter.Emit4(OpCode::INC, dst, left.reg);
	return ExprResult(dst);
}
ExprResult Parser::LedDec(ExprResult left) {
	Expect(TokenType::MINUS_MINUS);
	uint16_t dst = regAlloc.Alloc();
	emitter.Emit4(OpCode::DEC, dst, left.reg);
	return ExprResult(dst);
}
ExprResult Parser::LedAddEqual(ExprResult left) {
	Expect(TokenType::PLUS_EQUAL);
	ExprResult right = ParseExpression(+Precedense::PREC_SUM);
	if (right.type == Type::CONST) {
		emitter.Emit4(OpCode::ADDEQK, left.reg, AddConst(right.value));
	}
	else if (right.type == Type::REG) {
		emitter.Emit4(OpCode::ADDEQR, left.reg, right.reg);
	}
	return left;
}
ExprResult Parser::LedSubEqual(ExprResult left) {
	Expect(TokenType::MINUS_EQUAL);
	ExprResult right = ParseExpression(+Precedense::PREC_SUM);
	if (right.type == Type::CONST) {
		emitter.Emit4(OpCode::SUBEQK, left.reg, AddConst(right.value));
	}
	else if (right.type == Type::REG) {
		emitter.Emit4(OpCode::SUBEQR, left.reg, right.reg);
	}
	return left;
}
ExprResult Parser::LedMulEqual(ExprResult left) {
	Expect(TokenType::STAR_EQUAL);
	ExprResult right = ParseExpression(+Precedense::PREC_PRODUCT);
	if (right.type == Type::CONST) {
		emitter.Emit4(OpCode::MULEQK, left.reg, AddConst(right.value));
	}
	else if (right.type == Type::REG) {
		emitter.Emit4(OpCode::MULEQR, left.reg, right.reg);
	}
	return left;
}
ExprResult Parser::LedDivEqual(ExprResult left) {
	Expect(TokenType::SLASH_EQUAL);
	ExprResult right = ParseExpression(+Precedense::PREC_PRODUCT);
	if (right.type == Type::CONST) {
		emitter.Emit4(OpCode::DIVEQK, left.reg, AddConst(right.value));
	}
	else if (right.type == Type::REG) {
		emitter.Emit4(OpCode::DIVEQR, left.reg, right.reg);
	}
	return left;
}
ExprResult Parser::LedHat(ExprResult left) {
	Expect(TokenType::HAT);
	ExprResult right = ParseExpression(+Precedense::PREC_POW - 1);
	if (left.type == Type::CONST && right.type == Type::CONST) {
		left.value = std::pow(left.value, right.value);
		return left;
	}
	uint16_t dst = regAlloc.Alloc();
	if (left.type == Type::CONST && right.type == Type::REG) {
		emitter.Emit4(OpCode::EXPKR, dst, AddConst(left.value), right.reg);
	}
	if (left.type == Type::REG && right.type == Type::CONST) {
		if (right.value == 1.0) {
			dst = left.reg;
		}
		else if (right.value == 2.0) {
			emitter.Emit4(OpCode::MULRR, dst, left.reg, left.reg);
		}
		else if (right.value == 3.0) {
			emitter.Emit4(OpCode::MULRR, dst, left.reg, left.reg);
			emitter.Emit4(OpCode::MULRR, dst, dst, left.reg);
		}
		else {
			emitter.Emit4(OpCode::EXPRK, dst, left.reg, AddConst(right.value));
		}
	}
	if (left.type == Type::REG && right.type == Type::REG) {
		emitter.Emit4(OpCode::EXPRR, dst, left.reg, right.reg);
	}
	regAlloc.DeleteReg(left.reg);
	regAlloc.DeleteReg(right.reg);
	return ExprResult(dst);
}
ExprResult Parser::LedMod(ExprResult left) {
	Expect(TokenType::PERCENT);
	ExprResult right = ParseExpression(+Precedense::PREC_PRODUCT + 1);
	if (left.type == Type::CONST && right.type == Type::CONST) {
		left.value = std::fmod(left.value,right.value);
		return left;
	}
	uint16_t dst = regAlloc.Alloc();
	if (left.type == Type::CONST && right.type == Type::REG) {
		emitter.Emit4(OpCode::MODKR, dst, AddConst(left.value), right.reg);
	}
	if (left.type == Type::REG && right.type == Type::CONST) {
		emitter.Emit4(OpCode::MODRK, dst, left.reg, AddConst(right.value));
	}
	if (left.type == Type::REG && right.type == Type::REG) {
		emitter.Emit4(OpCode::MODRR, dst, left.reg, right.reg);
	}
	regAlloc.DeleteReg(left.reg);
	regAlloc.DeleteReg(right.reg);
	return ExprResult(dst);
}
ExprResult Parser::LedPlus(ExprResult left) {
	Expect(TokenType::PLUS);
	ExprResult right = ParseExpression(+Precedense::PREC_SUM + 1);
	if (left.type == Type::CONST && right.type == Type::CONST) {
		left.value += right.value;
		return left;
	}
	uint16_t dst = regAlloc.Alloc();
	if (left.type == Type::CONST && right.type == Type::REG) {
		emitter.Emit4(OpCode::ADDKR, dst, AddConst(left.value), right.reg);
	}
	if (left.type == Type::REG && right.type == Type::CONST) {
		emitter.Emit4(OpCode::ADDKR, dst, AddConst(right.value), left.reg);
	}
	if (left.type == Type::REG && right.type == Type::REG) {
		emitter.Emit4(OpCode::ADDRR, dst, left.reg, right.reg);
	}
	regAlloc.DeleteReg(left.reg);
	regAlloc.DeleteReg(right.reg);
	return ExprResult(dst);
}
ExprResult Parser::LedLess(ExprResult left) {
	Expect(TokenType::LESS);
	ExprResult right = ParseExpression(+Precedense::PREC_COMPARE);
	if (left.type == Type::CONST && right.type == Type::CONST) {
		left.value = static_cast<double>(left.value < right.value);
		return left;
	}
	uint16_t dst = regAlloc.Alloc();
	if (left.type == Type::CONST && right.type == Type::REG) {
		emitter.Emit4(OpCode::LESSKR, dst, AddConst(left.value), right.reg);
	}
	if (left.type == Type::REG && right.type == Type::CONST) {
		emitter.Emit4(OpCode::LESSRK, dst, left.reg, AddConst(right.value));
	}
	if (left.type == Type::REG && right.type == Type::REG) {
		emitter.Emit4(OpCode::LESSRR, dst, left.reg, right.reg);
	}
	regAlloc.DeleteReg(left.reg);
	regAlloc.DeleteReg(right.reg);
	return ExprResult(dst);
}
ExprResult Parser::LedGreater(ExprResult left) {
	Expect(TokenType::GREATER);
	ExprResult right = ParseExpression(+Precedense::PREC_COMPARE);
	if (left.type == Type::CONST && right.type == Type::CONST) {
		left.value = static_cast<double>(left.value > right.value);
		return left;
	}
	uint16_t dst = regAlloc.Alloc();
	if (left.type == Type::CONST && right.type == Type::REG) {
		emitter.Emit4(OpCode::LESSRK, dst, right.reg, AddConst(left.value));
	}
	if (left.type == Type::REG && right.type == Type::CONST) {
		emitter.Emit4(OpCode::LESSKR, dst, AddConst(right.value), right.reg);
	}
	if (left.type == Type::REG && right.type == Type::REG) {
		emitter.Emit4(OpCode::LESSRR, dst, right.reg, left.reg);
	}
	regAlloc.DeleteReg(left.reg);
	regAlloc.DeleteReg(right.reg);
	return ExprResult(dst);
}
ExprResult Parser::LedLE(ExprResult left) {
	Expect(TokenType::LE);
	ExprResult right = ParseExpression(+Precedense::PREC_COMPARE);
	if (left.type == Type::CONST && right.type == Type::CONST) {
		left.value = static_cast<double>(left.value <= right.value);
		return left;
	}
	uint16_t dst = regAlloc.Alloc();
	if (left.type == Type::CONST && right.type == Type::REG) {
		emitter.Emit4(OpCode::LESSRK, dst, right.reg, AddConst(left.value));
		emitter.Emit4(OpCode::NOT, dst);
	}
	if (left.type == Type::REG && right.type == Type::CONST) {
		emitter.Emit4(OpCode::LESSKR, dst,  AddConst(right.value),left.reg);
		emitter.Emit4(OpCode::NOT, dst);
	}
	if (left.type == Type::REG && right.type == Type::REG) {
		emitter.Emit4(OpCode::LESSRR, dst, right.reg, left.reg);
		emitter.Emit4(OpCode::NOT, dst);
	}
	regAlloc.DeleteReg(left.reg);
	regAlloc.DeleteReg(right.reg);
	return ExprResult(dst);
}
ExprResult Parser::LedGE(ExprResult left) {
	Expect(TokenType::GE);
	ExprResult right = ParseExpression(+Precedense::PREC_COMPARE);
	if (left.type == Type::CONST && right.type == Type::CONST) {
		left.value = static_cast<double>(left.value >= right.value);
		return left;
	}
	uint16_t dst = regAlloc.Alloc();
	if (left.type == Type::CONST && right.type == Type::REG) {
		emitter.Emit4(OpCode::LESSKR, dst, AddConst(left.value), right.reg);
		emitter.Emit4(OpCode::NOT, dst);
	}
	if (left.type == Type::REG && right.type == Type::CONST) {
		emitter.Emit4(OpCode::LESSRK, dst, left.reg, AddConst(right.value));
		emitter.Emit4(OpCode::NOT, dst);
	}
	if (left.type == Type::REG && right.type == Type::REG) {
		emitter.Emit4(OpCode::LESSRR, dst, left.reg, right.reg);
		emitter.Emit4(OpCode::NOT, dst);
	}
	regAlloc.DeleteReg(left.reg);
	regAlloc.DeleteReg(right.reg);
	return ExprResult(dst);
}
ExprResult Parser::LedEE(ExprResult left) {
	Expect(TokenType::EE);
	ExprResult right = ParseExpression(+Precedense::PREC_EQUALITY);
	if (left.type == Type::CONST && right.type == Type::CONST) {
		left.value = static_cast<double>(left.value - right.value <= 1e-14);
		return left;
	}
	uint16_t dst = regAlloc.Alloc();
	if (left.type == Type::CONST && right.type == Type::REG) {
		emitter.Emit4(OpCode::EERK, dst, right.reg, AddConst(left.value));
	}
	if (left.type == Type::REG && right.type == Type::CONST) {
		emitter.Emit4(OpCode::EERK, dst, left.reg, AddConst(right.value));
	}
	if (left.type == Type::REG && right.type == Type::REG) {
		emitter.Emit4(OpCode::EERR, dst, left.reg, right.reg);
	}
	regAlloc.DeleteReg(left.reg);
	regAlloc.DeleteReg(right.reg);
	return ExprResult(dst);
}
ExprResult Parser::LedNE(ExprResult left) {
	Expect(TokenType::NE);
	ExprResult right = ParseExpression(+Precedense::PREC_EQUALITY);
	if (left.type == Type::CONST && right.type == Type::CONST) {
		left.value = static_cast<double>(!(left.value - right.value <= 1e-14));
		return left;
	}
	uint16_t dst = regAlloc.Alloc();
	if (left.type == Type::CONST && right.type == Type::REG) {
		emitter.Emit4(OpCode::EERK, dst, right.reg, AddConst(left.value));
		emitter.Emit4(OpCode::NOT, dst);
	}
	if (left.type == Type::REG && right.type == Type::CONST) {
		emitter.Emit4(OpCode::EERK, dst, left.reg, AddConst(right.value));
		emitter.Emit4(OpCode::NOT,dst);
	}
	if (left.type == Type::REG && right.type == Type::REG) {
		emitter.Emit4(OpCode::EERR, dst, left.reg, right.reg);
		emitter.Emit4(OpCode::NOT, dst);
	}
	regAlloc.DeleteReg(left.reg);
	regAlloc.DeleteReg(right.reg);
	return ExprResult(dst);
}
ExprResult Parser::LedMinus(ExprResult left) {
	Expect(TokenType::MINUS);
	ExprResult right = ParseExpression(+Precedense::PREC_SUM + 1);
	if (left.type == Type::CONST && right.type == Type::CONST) {
		left.value -= right.value;
		return left;
	}
	uint16_t dst = regAlloc.Alloc();
	if (left.type == Type::CONST && right.type == Type::REG) {
		emitter.Emit4(OpCode::SUBKR, dst, AddConst(left.value), right.reg);
	}
	if (left.type == Type::REG && right.type == Type::CONST) {
		emitter.Emit4(OpCode::SUBRK,dst, left.reg,AddConst(right.value));
	}
	if (left.type == Type::REG && right.type == Type::REG) {
		emitter.Emit4(OpCode::SUBRR, dst, left.reg, right.reg);
	}
	regAlloc.DeleteReg(left.reg);
	regAlloc.DeleteReg(right.reg);
	return ExprResult(dst);
}
ExprResult Parser::LedMulti(ExprResult left) {
	Expect(TokenType::MULTI);
	ExprResult right = ParseExpression(+Precedense::PREC_PRODUCT + 1);
	if (left.type == Type::CONST && right.type == Type::CONST) {
		left.value *= right.value;
		return left;
	}
	uint16_t dst = regAlloc.Alloc();
	if (left.type == Type::CONST && right.type == Type::REG) {
		emitter.Emit4(OpCode::MULKR, dst, AddConst(left.value), right.reg);
	}
	if (left.type == Type::REG && right.type == Type::CONST) {
		emitter.Emit4(OpCode::MULKR, dst, AddConst(right.value), left.reg);
	}
	if (left.type == Type::REG && right.type == Type::REG) {
		emitter.Emit4(OpCode::MULRR, dst, left.reg, right.reg);
	}
	regAlloc.DeleteReg(left.reg);
	regAlloc.DeleteReg(right.reg);
	return ExprResult(dst);
}
ExprResult Parser::LedDiv(ExprResult left) {
	Expect(TokenType::DIV);
	ExprResult right = ParseExpression(+Precedense::PREC_PRODUCT + 1);
	if (left.type == Type::CONST && right.type == Type::CONST) {
		left.value /= right.value;
		return left;
	}
	uint16_t dst = regAlloc.Alloc();
	if (left.type == Type::CONST && right.type == Type::REG) {
		emitter.Emit4(OpCode::DIVKR, dst, AddConst(left.value), right.reg);
	}
	if (left.type == Type::REG && right.type == Type::CONST) {
		emitter.Emit4(OpCode::DIVRK, dst, left.reg, AddConst(right.value));
	}
	if (left.type == Type::REG && right.type == Type::REG) {
		emitter.Emit4(OpCode::DIVRR, dst, left.reg, right.reg);
	}
	regAlloc.DeleteReg(left.reg);
	regAlloc.DeleteReg(right.reg);
	return ExprResult(dst);
}
ExprResult Parser::LedParen(ExprResult left) {
	Token* name = Peek(-1);
	if (name->line != currentToken->line) {
		return NudParen();
	}
	Expect(TokenType::LPAREN);
	uint16_t funcId = 0;
	if (constance.GetBuiltin(name->text, funcId)) {
		uint16_t dst = regAlloc.Alloc();
		double argNum = ParseCall();
		emitter.Emit4(OpCode::CALL_BUILTIN, dst, funcId, AddConst(argNum));
		return ExprResult(dst);
	}
	Function func = funcTable.ResolveFunction(name->text);
	if (func.name != "") {
		uint16_t dst = regAlloc.Alloc();
		double argNum = ParseCall();
		emitter.Emit4(OpCode::CALL_FUNC, dst,Adduint32(func.pos),AddConst(argNum));
		return ExprResult(dst);
	}
	Error("The function is not defined");
	return ExprResult();
}
ExprResult Parser::LedAssign(ExprResult left) {
	Token* name = Peek(-1);
	Expect(TokenType::EQUAL);
	ExprResult right = ParseExpression(+Precedense::PREC_ASSIGN - 1);
	Local local = CurrentLocals().ResolveLocal(name->text);
	if (local.name == "") {
		local = CurrentLocals().DefineLocal(name->text);
	}
	if (right.type == Type::CONST) {
		emitter.Emit4(OpCode::MOVK, local.slot, AddConst(right.value));
	}
	else if (right.type == Type::REG) {
		emitter.Emit4(OpCode::MOVR, local.slot, right.reg);
		regAlloc.DeleteReg(right.reg);
	}
	return ExprResult(local.slot);
}
Token* Parser::Peek(int offset) {
	return &tokens[pos + offset];
}
bool Parser::Match(TokenType type) {
	if (currentToken->type == type) {
		Advance();
		return true;
	}
	return false;
}