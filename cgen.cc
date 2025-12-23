#include "cgen.h"
#include "cool-tree.h"
#include "emit.h"
#include "cool-tree.handcode.h"

// 全局变量初始化
CgenClassTable* codegen_classtable;
int labelnum = 0;

// Environment类实现
int Environment::LookUpVar(Symbol sym) {
    // 从当前作用域向上查找变量
    for (auto it = var_tables.rbegin(); it != var_tables.rend(); ++it) {
        auto& table = *it;
        if (table.find(sym) != table.end()) {
            return table[sym];
        }
    }
    return -1;  // 未找到
}

int Environment::LookUpParam(Symbol sym) {
    if (param_table.find(sym) != param_table.end()) {
        return param_table[sym];
    }
    return -1;
}

int Environment::LookUpAttrib(Symbol sym) {
    if (m_class_node != nullptr) {
        auto& idx_tab = m_class_node->GetAttribIdxTab();
        if (idx_tab.find(sym) != idx_tab.end()) {
            return idx_tab[sym];
        }
    }
    return -1;
}

void Environment::EnterScope() {
    var_tables.push_back(std::map<Symbol, int>());
}

void Environment::ExitScope() {
    if (!var_tables.empty()) {
        var_tables.pop_back();
    }
}

void Environment::AddVar(Symbol sym) {
    if (!var_tables.empty()) {
        auto& current_table = var_tables.back();
        int idx = current_table.size();
        current_table[sym] = idx;
    }
}

void Environment::AddParam(Symbol sym) {
    int idx = param_table.size();
    param_table[sym] = idx;
}

void Environment::AddObstacle() {
    // GC相关，暂时为空实现
}

void Environment::RemoveObstacle() {
    // GC相关，暂时为空实现
}

// CgenNode类实现
void CgenNode::install_attributes() {
    // 先继承父类的属性
    if (parentnd != nullptr) {
        attribs = parentnd->GetFullAttribs();
        attrib_idx_tab = parentnd->GetAttribIdxTab();
    } else {
        attribs.clear();
        attrib_idx_tab.clear();
    }

    // 添加当前类的属性
    Class_ class_ast = get_class();
    Features features = class_ast->features;
    for (int i = features->first(); features->more(i); i = features->next(i)) {
        Feature feature = features->nth(i);
        if (feature->is_attr()) {
            Attr attr = feature->get_attr();
            attribs.push_back(attr);
            attrib_idx_tab[attr->name] = attribs.size() - 1;
        }
    }
}

void CgenNode::install_methods() {
    // 先继承父类的方法
    if (parentnd != nullptr) {
        methods = parentnd->GetFullMethods();
        dispatch_idx_tab = parentnd->GetDispatchIdxTab();
    } else {
        methods.clear();
        dispatch_idx_tab.clear();
    }

    // 添加或覆盖当前类的方法
    Class_ class_ast = get_class();
    Features features = class_ast->features;
    for (int i = features->first(); features->more(i); i = features->next(i)) {
        Feature feature = features->nth(i);
        if (feature->is_method()) {
            Method method = feature->get_method();
            Symbol method_name = method->name;
            bool found = false;

            // 检查是否是覆盖父类方法
            for (size_t j = 0; j < methods.size(); ++j) {
                if (methods[j]->name == method_name) {
                    methods[j] = method;
                    found = true;
                    break;
                }
            }

            // 如果是新方法
            if (!found) {
                methods.push_back(method);
                dispatch_idx_tab[method_name] = methods.size() - 1;
            }
        }
    }
}

void CgenNode::code_protObj(ostream& s) {
    std::vector<Attr> full_attribs = GetFullAttribs();
    int obj_size = DEFAULT_OBJFIELDS + full_attribs.size();

    s << WORD << "-1" << endl;  // GC标记
    s << get_name()->get_string() << PROTOBJ_SUFFIX << LABEL;
    s << WORD << class_tag << "\t# class tag" << endl;
    s << WORD << obj_size << "\t# object size" << endl;
    s << WORD << get_name()->get_string() << DISPTAB_SUFFIX << endl;

    // 为每个属性生成初始值
    for (Attr attr : full_attribs) {
        if (attr->init->IsEmpty()) {
            // 使用默认值
            if (attr->type_decl->get_string() == "String") {
                s << WORD;
                s << "str_const0";
                s << "\t# default String" << endl;
            } else if (attr->type_decl->get_string() == "Int") {
                s << WORD;
                s << "int_const0";
                s << "\t# default Int" << endl;
            } else if (attr->type_decl->get_string() == "Bool") {
                s << WORD;
                s << "bool_const0";
                s << "\t# default Bool" << endl;
            } else {
                s << WORD << "0\t# default void" << endl;
            }
        } else {
            // 如果有初始表达式，这里暂时用0占位，实际初始化在init方法中完成
            s << WORD << "0\t# initialized in init" << endl;
        }
    }
}

void CgenNode::code_init(ostream& s) {
    s << get_name()->get_string() << CLASSINIT_SUFFIX << LABEL;

    // 保存寄存器
    emit_addiu(SP, SP, -12, s);
    emit_store(FP, 3, SP, s);
    emit_store(SELF, 2, SP, s);
    emit_store(RA, 1, SP, s);
    emit_addiu(FP, SP, 4, s);
    emit_move(SELF, ACC, s);

    // 调用父类init
    if (parentnd != nullptr && get_parent() != No_class) {
        emit_jal(get_parent()->get_string() + CLASSINIT_SUFFIX, s);
    }

    // 初始化当前类的属性
    std::vector<Attr> class_attribs = GetAttribs();
    std::map<Symbol, int> idx_tab = GetAttribIdxTab();
    for (Attr attr : class_attribs) {
        if (!attr->init->IsEmpty()) {
            int idx = idx_tab[attr->name];
            Environment env;
            env.SetClassNode(this);
            attr->init->code(s, env);
            emit_store(ACC, 3 + idx, SELF, s);
        }
    }

    // 返回self
    emit_move(ACC, SELF, s);

    // 恢复寄存器
    emit_load(FP, 3, SP, s);
    emit_load(SELF, 2, SP, s);
    emit_load(RA, 1, SP, s);
    emit_addiu(SP, SP, 12, s);
    emit_return(s);
}

void CgenNode::code_methods(ostream& s) {
    std::vector<Method> class_methods = GetMethods();
    for (Method method : class_methods) {
        method->code(s, this);
    }
}

// CgenClassTable类实现
CgenClassTable::CgenClassTable(Classes cs) {
    next_tag = 0;
    classes.clear();
    node_map.clear();

    // 安装基本类
    install_basic_classes();
    
    // 安装用户类
    install_classes(cs);
    
    // 构建继承树
    build_inheritance_tree();
    
    // 安装属性和方法
    for (CgenNode* node : classes) {
        node->install_attributes();
        node->install_methods();
    }
}

void CgenClassTable::install_basic_classes() {
    // 这里应该安装Object、IO、Int、Bool、String等基本类
    // 但在实际实现中，这些类可能已经由系统提供
}

void CgenClassTable::install_classes(Classes cs) {
    for (int i = cs->first(); cs->more(i); i = cs->next(i)) {
        Class_ cl = cs->nth(i);
        Symbol name = cl->name;
        Symbol parent = cl->parent;
        CgenNode* parentnd = nullptr;
        
        // 创建类节点
        CgenNode* node = new CgenNode(name, parent, parentnd, cl, next_tag++);
        classes.push_back(node);
        node_map[name] = node;
    }
}

void CgenClassTable::build_inheritance_tree() {
    // 设置父类节点
    for (CgenNode* node : classes) {
        Symbol parent_name = node->get_parent();
        if (node_map.find(parent_name) != node_map.end()) {
            node->parentnd = node_map[parent_name];
        }
    }
}

CgenNode* CgenClassTable::GetClassNode(Symbol sym) const {
    auto it = node_map.find(sym);
    if (it != node_map.end()) {
        return it->second;
    }
    return nullptr;
}

void CgenClassTable::code(ostream& s) {
    code_global_data(s);
    code_select_gc(s);
    code_constants(s);
    code_class_nameTab(s);
    code_class_objTab(s);
    code_dispatchTabs(s);
    code_protObjs(s);
    code_global_text(s);
    code_class_inits(s);
    code_class_methods(s);
}

void CgenClassTable::code_global_data(ostream& s) {
    s << ".data" << endl;
    s << ".align 4" << endl;
}

void CgenClassTable::code_select_gc(ostream& s) {
    // GC相关，暂时为空实现
}

void CgenClassTable::code_constants(ostream& s) {
    // 常量字符串
    s << "str_const0:" << endl;
    s << WORD << "0" << endl;
    s << WORD << "0" << endl;
    s << WORD << "0" << endl;
    s << ".asciiz \"\"" << endl;
    
    // 常量整数0
    s << "int_const0:" << endl;
    s << WORD << "3" << endl;  // class tag
    s << WORD << "4" << endl;  // size
    s << WORD << "Int_dt" << endl;
    s << WORD << "0" << endl;  // value
    
    // 常量布尔false
    s << "bool_const0:" << endl;
    s << WORD << "4" << endl;  // class tag
    s << WORD << "4" << endl;  // size
    s << WORD << "Bool_dt" << endl;
    s << WORD << "0" << endl;  // value
    
    // 常量布尔true
    s << "bool_const1:" << endl;
    s << WORD << "4" << endl;  // class tag
    s << WORD << "4" << endl;  // size
    s << WORD << "Bool_dt" << endl;
    s << WORD << "1" << endl;  // value
}

void CgenClassTable::code_class_nameTab(ostream& s) {
    s << "class_nameTab:" << endl;
    for (CgenNode* node : classes) {
        s << WORD << "str_" << node->get_name()->get_string() << endl;
    }
}

void CgenClassTable::code_class_objTab(ostream& s) {
    s << "class_objTab:" << endl;
    for (CgenNode* node : classes) {
        s << WORD << node->get_name()->get_string() << PROTOBJ_SUFFIX << endl;
        s << WORD << node->get_name()->get_string() << CLASSINIT_SUFFIX << endl;
    }
}

void CgenClassTable::code_dispatchTabs(ostream& s) {
    for (CgenNode* node : classes) {
        s << node->get_name()->get_string() << DISPTAB_SUFFIX << LABEL;
        std::vector<Method> methods = node->GetFullMethods();
        for (Method method : methods) {
            s << WORD << node->get_name()->get_string() << "_" << method->name->get_string() << endl;
        }
    }
}

void CgenClassTable::code_protObjs(ostream& s) {
    for (CgenNode* node : classes) {
        node->code_protObj(s);
    }
}

void CgenClassTable::code_global_text(ostream& s) {
    s << ".text" << endl;
    s << ".globl main" << endl;
    
    // 主函数
    s << "main:" << endl;
    emit_addiu(SP, SP, -4, s);
    emit_store(RA, 0, SP, s);
    
    // 创建Main对象并调用main方法
    s << "\tla $a0, Main_prot" << endl;
    s << "\tjal Object.copy" << endl;
    s << "\tjal Main_init" << endl;
    s << "\tjal Main_main" << endl;
    
    // 退出程序
    s << "\tli $v0, 10" << endl;
    s << "\tsyscall" << endl;
    
    emit_load(RA, 0, SP, s);
    emit_addiu(SP, SP, 4, s);
    s << "\tjr $ra" << endl;
}

void CgenClassTable::code_class_inits(ostream& s) {
    for (CgenNode* node : classes) {
        node->code_init(s);
    }
}

void CgenClassTable::code_class_methods(ostream& s) {
    for (CgenNode* node : classes) {
        node->code_methods(s);
    }
}

// 表达式节点的code()方法实现

// 整数常量
void int_const_class::code(ostream& s, Environment env) {
    emit_load_int(ACC, inttable.lookup_string(token->get_string()), s);
}

// 字符串常量
void string_const_class::code(ostream& s, Environment env) {
    emit_load_string(ACC, stringtable.lookup_string(token->get_string()), s);
}

// 布尔常量
void bool_const_class::code(ostream& s, Environment env) {
    emit_load_bool(ACC, BoolConst(val), s);
}

// 对象引用
void object_class::code(ostream& s, Environment env) {
    int idx;
    
    // 查找let变量
    if ((idx = env.LookUpVar(name)) != -1) {
        emit_load(ACC, idx + 1, SP, s);
    }
    // 查找参数
    else if ((idx = env.LookUpParam(name)) != -1) {
        emit_load(ACC, idx + 3, FP, s);
    }
    // 查找属性
    else if ((idx = env.LookUpAttrib(name)) != -1) {
        emit_load(ACC, idx + 3, SELF, s);
    }
    // self引用
    else if (name->get_string() == "self") {
        emit_move(ACC, SELF, s);
    }
}

// 赋值表达式
void assign_class::code(ostream& s, Environment env) {
    // 计算右侧表达式
    expr->code(s, env);
    
    // 找到左侧变量的位置并存储
    int idx;
    if ((idx = env.LookUpVar(name)) != -1) {
        emit_store(ACC, idx + 1, SP, s);
    } else if ((idx = env.LookUpParam(name)) != -1) {
        emit_store(ACC, idx + 3, FP, s);
    } else if ((idx = env.LookUpAttrib(name)) != -1) {
        emit_store(ACC, idx + 3, SELF, s);
    }
}

// 加法运算
void plus_class::code(ostream& s, Environment env) {
    // 计算e1并保存
    e1->code(s, env);
    emit_push(ACC, s);
    
    // 计算e2并复制
    e2->code(s, env);
    emit_jal("Object.copy", s);
    
    // 恢复e1的值
    emit_addiu(SP, SP, 4, s);
    emit_load(T1, 0, SP, s);
    
    // 提取整数部分
    emit_load(T1, 3, T1, s);
    emit_load(T2, 3, ACC, s);
    
    // 执行加法并存储
    emit_add(T3, T1, T2, s);
    emit_store(T3, 3, ACC, s);
}

// 条件表达式
void cond_class::code(ostream& s, Environment env) {
    // 计算条件表达式
    pred->code(s, env);
    
    // 提取布尔值
    emit_load(T1, 3, ACC, s);
    
    // 生成标签
    int label_false = labelnum++;
    int label_finish = labelnum++;
    
    // 条件跳转
    emit_beq(T1, ZERO, label_false, s);
    
    // then分支
    then_exp->code(s, env);
    emit_branch(label_finish, s);
    
    // else分支
    emit_label_def(label_false, s);
    else_exp->code(s, env);
    
    // 结束标签
    emit_label_def(label_finish, s);
}

// 循环表达式
void loop_class::code(ostream& s, Environment env) {
    int start = labelnum++;
    int finish = labelnum++;
    
    // 开始标签
    emit_label_def(start, s);
    
    // 计算条件
    pred->code(s, env);
    emit_load(T1, 3, ACC, s);
    
    // 如果条件为假，跳转到结束
    emit_beq(T1, ZERO, finish, s);
    
    // 执行循环体
    body->code(s, env);
    
    // 跳回开始
    emit_branch(start, s);
    
    // 结束标签
    emit_label_def(finish, s);
    
    // 循环表达式返回void
    emit_move(ACC, ZERO, s);
}

// let表达式
void let_class::code(ostream& s, Environment env) {
    // 计算初始值
    init->code(s, env);
    
    // 如果没有初始值，使用默认值
    if (init->IsEmpty()) {
        if (type_decl->get_string() == "String") {
            emit_load_address(ACC, "str_const0", s);
        } else if (type_decl->get_string() == "Int") {
            emit_load_address(ACC, "int_const0", s);
        } else if (type_decl->get_string() == "Bool") {
            emit_load_address(ACC, "bool_const0", s);
        }
    }
    
    // 将初始值压栈
    emit_push(ACC, s);
    
    // 进入新作用域并添加变量
    env.EnterScope();
    env.AddVar(identifier);
    
    // 计算body表达式
    body->code(s, env);
    
    // 退出作用域（弹出变量）
    emit_addiu(SP, SP, 4, s);
    env.ExitScope();
}

// new表达式
void new__class::code(ostream& s, Environment env) {
    if (type_name->get_string() == "SELF_TYPE") {
        // SELF_TYPE处理
        emit_load_address(T1, "class_objTab", s);
        emit_load(T2, 0, SELF, s);
        emit_sll(T2, T2, 3, s);
        emit_addu(T1, T1, T2, s);
        emit_push(T1, s);
        emit_load(ACC, 0, T1, s);
        emit_jal("Object.copy", s);
        emit_load(T1, 1, SP, s);
        emit_addiu(SP, SP, 4, s);
        emit_load(T1, 1, T1, s);
        emit_jalr(T1, s);
    } else {
        // 静态类型处理
        std::string protobj = type_name->get_string() + PROTOBJ_SUFFIX;
        emit_load_address(ACC, protobj.c_str(), s);
        emit_jal("Object.copy", s);
        std::string init = type_name->get_string() + CLASSINIT_SUFFIX;
        emit_jal(init.c_str(), s);
    }
}

// 块表达式
void block_class::code(ostream& s, Environment env) {
    // 依次执行所有表达式，最后一个表达式的值作为块的值
    for (int i = body->first(); body->more(i); i = body->next(i)) {
        body->nth(i)->code(s, env);
    }
}

// 方法调用
void dispatch_class::code(ostream& s, Environment env) {
    // 计算所有参数并压栈（从右到左）
    std::vector<Expression> actuals = GetActuals();
    for (auto it = actuals.rbegin(); it != actuals.rend(); ++it) {
        (*it)->code(s, env);
        emit_push(ACC, s);
    }
    
    // 计算对象表达式
    expr->code(s, env);
    
    // 检查对象是否为void
    int label_not_void = labelnum++;
    emit_bne(ACC, ZERO, label_not_void, s);
    emit_load_address(ACC, "str_const0", s);
    emit_load_imm(T1, 1, s);
    emit_jal("_dispatch_abort", s);
    emit_label_def(label_not_void, s);
    
    // 加载分发表
    emit_load(T1, 2, ACC, s);
    
    // 获取方法索引
    CgenNode* class_node = env.GetClassNode();
    int idx = class_node->GetDispatchIdxTab()[name];
    
    // 加载方法地址
    emit_load(T1, idx, T1, s);
    
    // 调用方法
    emit_jalr(T1, s);
}

// 辅助方法实现
std::vector<Expression> Dispatch::GetActuals() {
    std::vector<Expression> actuals;
    dispatch_class* disp = dynamic_cast<dispatch_class*>(this);
    if (disp != nullptr) {
        for (int i = disp->actual->first(); disp->actual->more(i); i = disp->actual->next(i)) {
            actuals.push_back(disp->actual->nth(i));
        }
    }
    return actuals;
}

std::vector<Expression> Cond::GetPreds() {
    std::vector<Expression> preds;
    cond_class* cond = dynamic_cast<cond_class*>(this);
    if (cond != nullptr) {
        preds.push_back(cond->pred);
    }
    return preds;
}

std::vector<Expression> Cond::GetThenArgs() {
    std::vector<Expression> then_args;
    cond_class* cond = dynamic_cast<cond_class*>(this);
    if (cond != nullptr) {
        then_args.push_back(cond->then_exp);
    }
    return then_args;
}

std::vector<Expression> Cond::GetElseArgs() {
    std::vector<Expression> else_args;
    cond_class* cond = dynamic_cast<cond_class*>(this);
    if (cond != nullptr) {
        else_args.push_back(cond->else_exp);
    }
    return else_args;
}

std::vector<CaseBranch> Case::GetCases() {
    std::vector<CaseBranch> cases;
    case_class* case_cls = dynamic_cast<case_class*>(this);
    if (case_cls != nullptr) {
        for (int i = case_cls->cases->first(); case_cls->cases->more(i); i = case_cls->cases->next(i)) {
            cases.push_back(case_cls->cases->nth(i));
        }
    }
    return cases;
}

// 方法的code()方法
void method_class::code(ostream& s, CgenNode* class_node) {
    s << class_node->get_name()->get_string() << "_" << name->get_string() << LABEL;
    
    // 保存寄存器
    emit_addiu(SP, SP, -12, s);
    emit_store(FP, 3, SP, s);
    emit_store(SELF, 2, SP, s);
    emit_store(RA, 1, SP, s);
    emit_addiu(FP, SP, 4, s);
    emit_move(SELF, ACC, s);
    
    // 设置参数环境
    Environment env;
    env.SetClassNode(class_node);
    for (int i = formals->first(); formals->more(i); i = formals->next(i)) {
        env.AddParam(formals->nth(i)->name);
    }
    
    // 计算方法体
    expr->code(s, env);
    
    // 恢复寄存器
    emit_load(FP, 3, SP, s);
    emit_load(SELF, 2, SP, s);
    emit_load(RA, 1, SP, s);
    emit_addiu(SP, SP, 12, s);
    
    // 弹出参数
    int num_args = formals->length();
    emit_addiu(SP, SP, num_args * 4, s);
    
    // 返回
    emit_return(s);
}

#endif // __CGEN_H__