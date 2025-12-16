#pragma once
#include <exception>
#include <string>
enum except_type { MemoryAllocateError, IndexOutOfRange, SizeBelowZero, NegativeRange, OperationNotSupported, EndOfStream, NotImplemented };
#include<iostream>

class SetException : public std::exception {
public:
	except_type id;
public:
	SetException(except_type id) { this->id = id; }
	const char* what() const noexcept override {
		if (id == MemoryAllocateError) return "Cannot allocate memory.";
		if (id == IndexOutOfRange) return "Subscirpt index out of range.";
		if (id == SizeBelowZero) return "Size below zero.";
		if (id == NegativeRange) return "Range is less than zero.";
		if (id == OperationNotSupported) return "Operation not supported for this sequence type.";
		if (id == EndOfStream) return "End of stream reached.";
		if (id == NotImplemented) return "Operation not implemented.";
		return "Unknown exception.";
	}
};
