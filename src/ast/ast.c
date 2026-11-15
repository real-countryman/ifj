/**
 * @file src/ast/ast.c
 * @brief Implementation of AST (base + FUNEXP, BOOLTHEN, CONTROL,VALMEM, EXTKW, PARAMLISTS)
 * @author Michal Holeša <xholesm00>
 */

#include "ast.h"
#include "../global_utils/allocator/allocator.h"

#include <stdlib.h>
#include <string.h>
