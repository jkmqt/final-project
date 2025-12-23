# Makefile for COOL PA5 Code Generator

# 编译器设置
CXX = g++
CXXFLAGS = -g -Wall -Wno-unused-variable -std=c++11
LDFLAGS = -g

# 目标文件
TARGET = cgen

# 源文件
SRCS = cgen.cc cgen-phase.cc cool-tree.cc emit.cc cgen_supp.cc

# 头文件
HDRS = cgen.h cool-tree.h emit.h cool-tree.handcode.h

# 目标规则
all: $(TARGET)

$(TARGET): $(SRCS)
	$(CXX) $(CXXFLAGS) $(SRCS) -o $(TARGET)

# 清理规则
clean:
	rm -f $(TARGET) *.o *.s *.txt core

# 测试规则
test:
	./lexer hello.cl | ./parser hello.cl 2>&1 | ./semant hello.cl 2>&1 | ./cgen -o hello.s hello.cl
	/usr/class/bin/spim -file hello.s

# 链接官方工具
link:
	ln -sf /usr/class/bin/lexer .
	ln -sf /usr/class/bin/parser .
	ln -sf /usr/class/bin/semant .

# 完整编译和测试
fulltest: clean all link test

.PHONY: all clean test link fulltest