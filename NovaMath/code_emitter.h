#pragma once
#include <vector>
#include <stdint.h>
#include "opcode.h"
#include "instr.h"
struct CodeBuffer {
	CodeBuffer() {
		buffer.reserve(256);
	}
	std::vector<Instr> buffer;
};
class CodeEmitter {
public:
	CodeEmitter() = default;
	size_t Emit4(OpCode op, uint16_t a = 0, uint16_t b = 0, uint16_t c = 0) {
		size_t size = buffer->buffer.size();
		buffer->buffer.push_back(Instr{ op,a,b,c });
		return size;
	}
	uint32_t GetCurrentIp() const {
		return static_cast<uint32_t>(main.buffer.size());
	}
	void BeginTemporaryBuffer(CodeBuffer* codeBuffer) {
		buffer = codeBuffer;
	}
	void EndTemporaryBuffer() {
		buffer = &main;
	}
	void Append(CodeBuffer* codeBuffer) {
		buffer->buffer.insert(buffer->buffer.end(),
			std::make_move_iterator(codeBuffer->buffer.begin()),
			std::make_move_iterator(codeBuffer->buffer.end()));
	}
	Instr& GetInstr(size_t idx) {
		return buffer->buffer[idx];
	}
	std::vector<Instr>& GetBin() {
		return main.buffer;
	}
private:
	CodeBuffer main;
	CodeBuffer* buffer = &main;
};