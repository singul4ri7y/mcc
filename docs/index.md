# MCC

MCC (Material C Compiler) is a C compiler project focused on bringing memory
safety to C and building an optimization pipeline around LLVM passes.

## Our goals

- **Memory safety for C.** Make memory safety a compiler concern, helping
  programmers avoid invalid memory accesses and lifetime errors.
- **Optimization through LLVM passes.** Develop a pass-based optimization
  pipeline using LLVM to analyze and transform compiled programs.
- **A foundation in C99.** Build on C99 support as the foundation for Material C
  and its safety features.

MCC is under active development toward these goals.

## Documentation

- [Arena](arena.md): allocation, ownership, examples, implementation, and testing.
