# Design note: P<NN> <title>

Status: proposed | confirmed | built
Tasks covered: P<NN>.1 to P<NN>.<M>

## 1. Goal in plain language
Two or three sentences. What can the engine do after this phase that it could not before?

## 2. Proposal (written BEFORE any code)

### 2.1 What will be built
Files, types and function signatures. Public headers shown in full, bodies omitted.

### 2.2 How the pieces fit
A call flow or small diagram: who calls whom, who owns what memory, what crosses the host/device boundary.

### 2.3 Why this design
One entry per decision:
- **Decision:** what was chosen
- **Reason:** why, tied to this project
- **Rejected alternative:** what else was possible
- **Cost:** what this choice makes harder

### 2.4 C++ concepts used here
Plain-language explanation of each feature as it is used in this code (templates, RAII, move semantics, constexpr, std::span, __host__ __device__, memory layout, SoA vs AoS, POD for GPU data, and so on). Explain what it does in this file, not in general.

### 2.5 Decisions for you
| # | Question | Recommended default | Cheap now, costly later? |
|---|----------|--------------------|--------------------------|

### 2.6 How it will be tested
Which tests, which gate, which tolerances and why.

## 3. Your decisions (filled in after review)
| # | Decision | Notes |
|---|----------|-------|

## 4. As built (written AFTER the tasks land)
- **Deviations from the proposal, and why:**
- **Files changed:**
- **Tests run, with real numbers:**
- **Known limitations:**
- **How to change each decision later:**

## 5. Change log
- <date>: <what changed and why>
