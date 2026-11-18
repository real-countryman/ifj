# example of the AST

## Source

```scala
import ifj26.*
@main def main(): Unit =
  val x = twice(3)           // twice is defined later, parser: UNKNOWN
  val y: Double = x
  val z = if x > 2 then y else 1.5
  print(z)
def twice(a: Int) = a * 2    // return type omitted
```

## Tree

```
ast_t
 +-> FUNC main         ret=Unit, is_main, param_lists=() (one empty list)
 |    +-> DECL val x : Int              // inferred from twice(3)
 |    |    +-> CALL twice : Int
 |    |         +-> arglist -> INT 3 : Int
 |    +-> DECL val y : Double
 |    |    +-> VAR x : Int, int2float   // Int used as Double
 |    +-> DECL val z : Double           // Int / Double branches -> Double
 |    |    +-> IF : Double
 |    |         +-> cond : BINARY GT : Boolean (VAR x : Int, INT 2 : Int)
 |    |         +-> then : block -> EXPR VAR y : Double
 |    |         +-> else : block -> EXPR DOUBLE 1.5 : Double
 |    +-> EXPR CALL print : Unit
 |         +-> arglist -> VAR z : Double
 +-> FUNC twice        ret=Int (inferred), param_lists=(a: Int)
      +-> EXPR BINARY MUL : Int (VAR a : Int, INT 2 : Int)
```
