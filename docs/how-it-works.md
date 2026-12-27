# Building a game on the console it runs on

*How Mochi Builder puts a lifter, a C compiler and a linker into one PS5 app. MochiKernel, December 2026.*

## Summary

A static recompilation turns a game's program into C once, and an ordinary compiler turns that C into a native program. The result is made from the game, so it can't be shared: everybody has to build it from their own copy. Until now that meant a computer, several tools and a lot of disk space.

This project does the whole build inside a PS5 app. For Splatoon Raiders, 257,323 functions become 1,497 MB of C and then a 450 MB code file in **21 minutes and 42 seconds**, with no computer involved. The file is byte for byte the one that a Mac makes from the same input.

We were not the first to run Clang on a PS5. [dread-ps5](https://github.com/ayanemran/dread-ps5) by ayanemran did that, and showed how to get both Clang and Python into an app. What is new here is the way the parts work together on a game of this size, and the checks that the result is right.

## 1. The job

![From a .nup file to the running game](job.svg)

The Switch 2 has an ARM64 processor, the PS5 an x86-64 one. The machine code of one means nothing to the other. An emulator translates while the game runs. A static recompiler translates everything before, so nothing of that is left to do while you play.

## 2. What the lifter does

Here is a small function, written by hand for this text. It takes damage from a health value and stops at zero:

```asm
ldr  w8, [x0, #16]      ; load health
subs w8, w8, w1         ; subtract the damage, set the flags
csel w8, wzr, w8, lt    ; below zero? then zero
str  w8, [x0, #16]      ; store it
ret
```

If you know x86-64: `ldr` and `str` are `mov` from and to memory, `subs` is `sub`, and `csel` is close to `cmov`. The lifter writes C for each instruction on its own. This is its output for the third one:

```c
{ uint64_t _r = (c->n != c->v) ? (uint64_t)0 : c->x[8]; _r &= 0xFFFFFFFFULL; c->x[8] = _r; }
```

`c` is a structure with the ARM processor's registers and flags. "Less than" means that the flags N and V differ, and that is just what the C says. Clang then makes this of it:

```asm
xor   esi, esi              ; zero
cmp   r9d, r11d             ; V and N
cmove rsi, r10              ; the same? then keep the value
mov   qword ptr [rdi+0x40], rsi   ; c->x[8]
```

The C is long and ugly, and nobody has to read it. The compiler has to, 1.5 GB of it, and that is the real problem.

The lifter is [ps5-kit](https://github.com/Cloudiny/dkb-ps5-recomp)'s and is not changed. It is written in Python, and uses four packages from outside Python. An app can't load them, so `lifter/_lift.cpp` does the work of three as one built-in module. The fourth only makes a report.

## 3. What a PS5 app may not do

Compilers expect a normal computer. An app doesn't get one, and most of the work was finding out where that matters.

| A compiler expects | In a PS5 app | What we do |
|---|---|---|
| to start other programs | not possible | compiler, linker and Python are functions in one program |
| to map files into memory | not allowed | a small patch makes LLVM read them ([ps5-clang](https://github.com/MochiKernel/ps5-clang)) |
| memory from `mmap` for the output | less than 1 GB | the linker takes it from the heap |
| Python to find its own library | its way of searching fails | 364 modules are built into Python at the start |
| wide text with 4 bytes a letter | 2 bytes | own versions of those functions (from dread-ps5) |

There is one more trap. The PS5's own compiler settings can't build LLVM: they treat the alignment of empty base classes in another way, and LLVM depends on it. So LLVM is built with ordinary Clang 18 for FreeBSD, plus the PS5's headers and macros.

## 4. Everything at the same time

The simple way is one step after the other: lift, save the C, compile, link. In our separate tests the lifter alone took 11 minutes, and compiling was estimated at 20 more. Instead, a compiler thread takes each piece as soon as the lifter has written it.

![The lifter, the queue, the compiler threads and the linker](together.svg)

![MB of C written and compiled during one build](timeline.svg)

The gap between the lines is C that waits or is being compiled. If the queue is full, the lifter waits, and from about minute 9 it was close to full all the time: the compiler sets the pace, not the lifter. The compiler was slower between minutes 5 and 10; we have not looked into why.

Three choices matter here:

- **Small pieces.** A 25 MB file of C needs about 1.75 GB of memory in Clang, so six at once did not fit. A 4 MB file needs about 0.4 GB.
- **The C never goes to the disk.** That saves 1.5 GB of writing and reading.
- **Finished objects stay.** Each name holds a hash of the C and the compiler's options. If the app is closed, the next build keeps every object whose hash still fits, and compiles only the rest.

## 5. Memory was the slow part

With 12 threads, the first version was only about five times as fast as one thread. The threads were waiting for each other: a compiler asks for memory all the time, and everybody used the same heap with one lock.

`app/fast_heap.c` gives each thread a heap of its own for small pieces, so most requests need no lock.

![Compile speed by threads and memory allocator](speed.svg)

That made 12 threads 1.6 times as fast. A 13th thread made it slower again in our test.

The new heap had its own mistake. It kept every page for the size it was first used for, so memory only grew, and the first full build ran out after 10 minutes. Now each thread gives its empty pages back after every file. The most that a full build used is 10.2 GB.

## 6. Is the result right?

A build that finishes is not yet a build that is right. We compared each step with a computer:

| Step | Compared with | Result |
|---|---|---|
| One compiled file | Clang on a Mac | all 13,451 sections the same, but for the version text |
| Lifter | the ordinary lifter's 81 files | byte for byte the same |
| Linker | `ld.lld` on a Mac | byte for byte the same |
| Whole build | the same builder on a Mac | byte for byte the same |

This works because nothing depends on which thread is first: the objects are sorted by name before they are linked. The app also knows the hash that a build should have. If yours is different, it says so instead of letting you play with a broken file.

## 7. The numbers

Splatoon Raiders 1.1.1, PS5 with firmware 13.60, started with nothing built.

| Part | Time |
|---|---|
| Read the `.nup` file and check it | 4 s |
| Read the program and find 257,323 functions | 68 s |
| Write and compile 1,497 MB of C (350 files) | 1,223 s |
| Link | 6 s |
| **All of it** | **1,302 s** |

An earlier full build took 1,298 s. A Mac with an M4 needs 14 minutes and 40 seconds with 9 threads.

## 8. How the game uses it

The game comes as two parts. Its app has the runtime: graphics, sound, input and saves. It holds nothing from the game. `game_code.so` is what your console built. When the app starts, it loads that file, connects the two by the names of their functions, and makes the code executable. The game then reads its pictures, sounds and levels straight out of your `.nup` file.

## 9. What is not done

- Only one game was built this way so far. A second one will show what is still made for the first.
- Only firmware 13.60 was tested.
- Compiling sets the pace. Our Clang is not built with a profile of its own work, as some ready-made ones are; that could make it faster, and we have not tried it.
- The app has to stay open during the build. If it is closed, finished objects are kept, but the lifter starts again.

## Words used here

- **Lifter:** a program that turns machine code back into source code, here C.
- **Object:** the machine code of one source file, before linking.
- **Linker:** joins objects into one program.
- **Heap:** where a program gets memory while it runs.
- **Hash:** a short number made from a file. Different files practically always have different ones.
- **`.nup`:** a file with a game's decrypted program and data.

## Credits

[dread-ps5](https://github.com/ayanemran/dread-ps5), [ps5-kit](https://github.com/Cloudiny/dkb-ps5-recomp), [LLVM](https://llvm.org), [Python](https://www.python.org), suyu's instruction translator, and [ps5-payload-sdk](https://github.com/ps5-payload-dev/sdk). The [README](../README.md) says what comes from whom, and [app/NOTES.md](../app/NOTES.md) has all the measurements.
