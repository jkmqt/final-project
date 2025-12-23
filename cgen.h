#ifndef __CGEN_H__
#define __CGEN_H__

#include <iostream>
#include <vector>
#include <map>
#include <string>
#include "cool-tree.h"
#include "emit.h"

// 常量定义
#define PROTOBJ_SUFFIX "_prot"
#define CLASSINIT_SUFFIX "_init"
#define DISPTAB_SUFFIX "_dt"
#define DEFAULT_OBJFIELDS 3  // tag, size, dispatch_table

// 寄存器定义
#define ACC $a0  // 累加器
#define SELF $a1 // self对象
#define FP $fp   // 帧指针
#define SP $sp   // 栈指针
#define RA $ra   // 返回地址
#define T1 $t1   // 临时寄存器1
#define T2 $t2   // 临时寄存器2
#define T3 $t3   // 临时寄存器3
#define ZERO $zero // 零寄存器

// 全局变量
extern CgenClassTable* codegen_classtable;
extern int labelnum;

extern const bool BoolConst(bool val);

// 环境类，用于跟踪代码生成时的上下文信息
class Environment {
private:
    std::vector<std::map<Symbol, int>> var_tables;  // let变量表（支持嵌套作用域）
    std::map<Symbol, int> param_table;             // 方法参数表
    CgenNode* m_class_node;                        // 当前类节点

public:
    Environment() {
        EnterScope();  // 初始作用域
        param_table.clear();
        m_class_node = nullptr;
    }

    // 变量查找方法
    int LookUpVar(Symbol sym);      // 查找let变量
    int LookUpParam(Symbol sym);    // 查找方法参数
    int LookUpAttrib(Symbol sym);   // 查找类属性

    // 作用域管理
    void EnterScope();              // 进入新作用域
    void ExitScope();               // 退出作用域

    // 变量添加方法
    void AddVar(Symbol sym);        // 添加let变量
    void AddParam(Symbol sym);      // 添加方法参数

    // 类节点管理
    void SetClassNode(CgenNode* node) { m_class_node = node; }
    CgenNode* GetClassNode() const { return m_class_node; }

    // GC相关
    void AddObstacle();
    void RemoveObstacle();
};

// CgenNode类，表示一个类的代码生成节点
class CgenNode {
private:
    Symbol name;                    // 类名
    Symbol parent;                  // 父类名
    CgenNode* parentnd;             // 父类节点
    Class_ cl;                      // 类AST节点
    int class_tag;                  // 类标签

    std::vector<Attr> attribs;      // 类的所有属性（包括继承的）
    std::vector<Method> methods;    // 类的所有方法（包括继承的）
    std::map<Symbol, int> attrib_idx_tab;  // 属性索引表
    std::map<Symbol, int> dispatch_idx_tab; // 方法索引表

public:
    CgenNode(Symbol n, Symbol p, CgenNode* pn, Class_ c, int tag)
        : name(n), parent(p), parentnd(pn), cl(c), class_tag(tag) {}

    // 获取类信息
    Symbol get_name() const { return name; }
    Symbol get_parent() const { return parent; }
    CgenNode* get_parentnd() const { return parentnd; }
    Class_ get_class() const { return cl; }
    int get_tag() const { return class_tag; }

    // 属性和方法管理
    const std::vector<Attr>& GetAttribs() const { return attribs; }
    const std::vector<Attr>& GetFullAttribs() const { return attribs; }
    const std::vector<Method>& GetMethods() const { return methods; }
    const std::vector<Method>& GetFullMethods() const { return methods; }

    const std::map<Symbol, int>& GetAttribIdxTab() const { return attrib_idx_tab; }
    const std::map<Symbol, int>& GetDispatchIdxTab() const { return dispatch_idx_tab; }

    // 代码生成方法
    void code_protObj(ostream& s);
    void code_init(ostream& s);
    void code_methods(ostream& s);

    // 辅助方法
    void install_attributes();
    void install_methods();
};

// CgenClassTable类，管理所有类的代码生成
class CgenClassTable {
private:
    std::vector<CgenNode*> classes;              // 所有类节点
    std::map<Symbol, CgenNode*> node_map;        // 类名到节点的映射
    int next_tag;                                // 下一个可用的类标签

public:
    CgenClassTable(Classes cs);

    // 类节点管理
    CgenNode* GetClassNode(Symbol sym) const;
    const std::vector<CgenNode*>& GetClassNodes() const { return classes; }

    // 代码生成方法
    void code(ostream& s);

    // 辅助方法
    void install_basic_classes();
    void install_classes(Classes cs);
    void build_inheritance_tree();

    // 代码生成子方法
    void code_global_data(ostream& s);
    void code_select_gc(ostream& s);
    void code_constants(ostream& s);
    void code_class_nameTab(ostream& s);
    void code_class_objTab(ostream& s);
    void code_dispatchTabs(ostream& s);
    void code_protObjs(ostream& s);
    void code_global_text(ostream& s);
    void code_class_inits(ostream& s);
    void code_class_methods(ostream& s);
};

// 扩展Expression类，添加辅助方法
class Expression {
public:
    virtual void code(ostream& s, Environment env) = 0;
    virtual bool IsEmpty() const { return false; }
};

// 扩展Dispatch类，添加获取参数的方法
class Dispatch {
public:
    std::vector<Expression> GetActuals();
};

// 扩展Cond类，添加获取条件分支的方法
class Cond {
public:
    std::vector<Expression> GetPreds();
    std::vector<Expression> GetThenArgs();
    std::vector<Expression> GetElseArgs();
};

// 扩展Case类，添加获取case的方法
class Case {
public:
    std::vector<CaseBranch> GetCases();
};

#endif // __CGEN_H__