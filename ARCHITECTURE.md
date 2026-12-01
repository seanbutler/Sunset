# Architecture & Refactoring TODO

Improvements to code structure, modularity, testability, and cleanliness.

**Scale:** Impact and Effort are **Low / Medium / High**. Best targets are High Impact + Low Effort.

## Code Organization & Modularity

- [ ] **Extract Sim struct from main.cpp into its own file.** `src/sim.h/cpp` would hold simulation state (road, world, camera, speed, etc.). Right now main() is a 400+ line god function managing driving, rendering, input, file hot-reload, and screensaver mode all at once.
  - **Impact: High** | **Effort: High** | Untangles main(), improves testability, enables hot-reload separation. High effort to extract and re-thread dependencies.

- [ ] **Separate scene language into proper modules.** Currently lexer, parser, and loader are all anonymous-namespace functions in `scene_lang.cpp`. Create `Lexer`, `Parser`, and `SceneLoader` classes with public interfaces and unit tests.
  - **Impact: Medium** | **Effort: High** | Improves clarity, enables unit testing, but significant restructuring of scene_lang.cpp.

- [ ] **Extract hot-reload logic from main.cpp.** File time tracking and reload detection should live in a `FileWatcher` or `AssetManager` class, not scattered through main's loop.
  - **Impact: Medium** | **Effort: Medium** | Isolates a cross-cutting concern, makes main() cleaner. Moderate effort to extract.

- [ ] **Decouple Canvas from SDL rendering details.** `Canvas` should be a rendering command buffer/interface, not tight to SDL. This would allow offline rendering (screenshots, tests) or future renderer backends.
  - **Impact: Medium** | **Effort: High** | Nice-to-have abstraction; enables testing and backend swaps. High refactor cost with little immediate payoff.

- [ ] **Create a World/PropInstance factory.** Right now `world.cpp` has deeply nested anonymous functions for spawn rules, frame transforms, window grids, etc. A factory pattern would make this more testable and extensible.
  - **Impact: Medium** | **Effort: High** | Makes world generation clearer and testable, but deeply nested code is complex to refactor.

## State Management

- [ ] **Centralize drive input and vehicle state.** Currently steering, cruise, speed, lateral position are scattered across `Sim` and `main()`'s local variables. Move to a `DriveInput` and `VehicleState` class.
  - **Impact: Medium** | **Effort: Medium** | Improves state clarity; pairs well with Sim extraction. Moderate refactor scope.

- [ ] **Replace magic numbers with named constants.** Examples: `0.9f` and `0.28f` in headlight spread (renderer.cpp), `6.0f` and `1.2f` in various easing formulas, `1.3f` and `1.4f` in screen-space calculations. Collect into `src/constants.h` or class constants.
  - **Impact: Low** | **Effort: Low** | Quick wins in readability. Grep-and-replace style refactor.

- [ ] **Formalize expression contexts.** `EvalCtx` with its rng and vars map works, but should be more typed. Consider visitor pattern for `Expr` evaluation instead of recursive `eval()`.
  - **Impact: Low** | **Effort: Medium** | Improves code clarity; not blocking. Moderate refactor of evaluator logic.

## Error Handling & Validation

- [ ] **Consistent error reporting strategy.** Mix of exceptions (ParseError), fatal() calls, and silent failures. Should be one pattern: either exceptions, or Result<T, Error> return types.
  - **Impact: Medium** | **Effort: Medium** | Improves robustness and debugging. Requires audit of all error paths.

- [ ] **Validate scene data after loading.** No checks for cycles, negative ranges, missing prop references, or invalid parameter names. Add a `ValidateSceneDef()` function that catches these before they crash at runtime.
  - **Impact: Medium** | **Effort: Medium** | Catches bugs early, improves user experience. Requires enumerating all possible errors.

## Code Smells & Cleanup

- [ ] **Remove commented-out code.** The sine-wave suspension code in `main.cpp` line 371 should either be restored or deleted. Document the why if keeping disabled code.
  - **Impact: Low** | **Effort: Low** | Cleanliness; trivial change.

- [ ] **Eliminate magic Frame transforms.** The `Frame` struct and `transformed()` function in `world.cpp` are powerful but hidden. Promote them to public: `src/transform.h` with clear semantics for prop-local vs. world vs. road frames.
  - **Impact: Medium** | **Effort: Medium** | Improves code clarity and reusability. Moderate refactor to extract and document.

- [ ] **Decouple prop spawning from zone traversal.** `World::update()` and `RuleState` logic in `world.cpp` is complex state machine. Consider a Zone state machine or rule evaluator class.
  - **Impact: High** | **Effort: High** | Makes World much clearer and more maintainable. Complex state logic to untangle.

- [ ] **Separate concerns in drawInstance().** The function handles both silhouette fills and light glows. Split into `drawInstanceSilhouette()` and `drawInstanceLights()`.
  - **Impact: Low** | **Effort: Low** | Improves clarity; straightforward split.

- [ ] **Use enums for string keys.** Scene language uses strings for zone names, prop names, anchor names. Errors are common (typos in scene files). Consider interning to indices or strongly-typed names.
  - **Impact: Medium** | **Effort: Medium-High** | Catches errors early; requires refactoring parser and world loader.

## Testing & Verification

- [ ] **Add unit tests for expression evaluation.** `Expr::eval()` has no tests; ranges, arithmetic, and rand() are error-prone. Write tests for parser and evaluator separately.
  - **Impact: Medium** | **Effort: Medium** | Catches bugs and regressions; requires test framework setup and test suite.

- [ ] **Test scene language parsing.** Create a test suite for lexer and parser with valid and invalid inputs.
  - **Impact: Medium** | **Effort: Medium** | Improves robustness; test infrastructure reused from above.

- [ ] **Testable rendering.** Right now rendering is tightly bound to main loop. Extract a `RenderFrame()` function that takes state structs and produces drawable commands, decoupling from SDL loop.
  - **Impact: High** | **Effort: High** | Enables offline rendering and testing; significant refactor of main loop.

## Abstractions & Patterns

- [ ] **Value-semantic Expr builder.** Currently using `std::shared_ptr<const Expr>` throughout. Consider expression arena or builder pattern for simpler lifetime management.
  - **Impact: Low** | **Effort: Medium** | Improves code clarity; not a bottleneck. Moderate refactor of allocator logic.

- [ ] **Road as an interface.** `Road` class is fairly monolithic. Could extract path queries as a pure interface (`IPath`, `at()`, etc.) so road generation and querying are more testable.
  - **Impact: Medium** | **Effort: Medium** | Improves testability; moderate refactor to split generation and query.

- [ ] **Lighting as a system.** `lightAt()` in renderer is a sum of contributions. Formalize this as a `LightingEnvironment` with components (headlight, ambient, street lights) that compose.
  - **Impact: Medium** | **Effort: Medium** | Improves code organization; moderate refactor of shade() logic.

- [ ] **Material/shading model.** Right now shade() does ad-hoc blending. Should formalize (albedo + environment + silhouette blending) as a coherent shader model.
  - **Impact: Medium** | **Effort: Medium-High** | Improves rendering clarity; complex to refactor without bugs.

## Performance Concerns

- [ ] **Bounds checking in drawItems visibility.** The `visible()` lambda in `drawItems()` recalculates tangent every frame. Cache in `RoadSample`.
  - **Impact: Low** | **Effort: Low** | Micro-optimization; trivial change.

- [ ] **Road sample cache efficiency.** `Road::at()` does linear search in some cases. Document or optimize sampling strategy.
  - **Impact: Low** | **Effort: Medium** | Minor performance gain; requires careful profiling and benchmarking.

- [ ] **Instance transform caching.** `transformed()` is called per-spawn. If rules are deterministic, cache transformed instances.
  - **Impact: Low** | **Effort: Low-Medium** | Optimization opportunity; profile first to confirm bottleneck.

## Configuration & Constants

- [ ] **Scene/screensaver settings structure.** Currently mode (app vs. screensaver) is handled with `#ifdef SUNSET_SCREENSAVER` and scattered flags. Use a `BuildMode` or `AppConfig` struct.
  - **Impact: Medium** | **Effort: Medium** | Improves maintainability; moderate refactor of main().

- [ ] **Camera constants grouped.** `kVFov`, eye height, FOV are scattered. Create a `CameraConfig` struct.
  - **Impact: Low** | **Effort: Low** | Quick refactor; improves tuneability.

- [ ] **Road generation parameters exposed.** Spline tessellation, arc-length step, spawn lookahead are buried in code. Move to `RoadConfig` or scene-definable parameters.
  - **Impact: Medium** | **Effort: Medium** | Improves flexibility; moderate refactor of Road and scene loader.

## Documentation

- [ ] **Document frame conventions.** Code comments mention "prop-local: x toward road, y up, z along road" vs. "vehicle-local: x right, y up, z forward". Formalize in a `Frames.md` or add to README.
  - **Impact: Low** | **Effort: Low** | Improves clarity for future developers; writing task.

- [ ] **Document World/zone state machine.** How `RuleState`, zone spans, and anchors work is not obvious. Add a detailed comment or separate document.
  - **Impact: Medium** | **Effort: Low-Medium** | Clarifies complex logic; writing task with some code examples.

- [ ] **Document expression evaluation semantics.** When are ranges re-rolled? How do anchors resolve? Document in `scene_lang.h` or a guide.
  - **Impact: Low** | **Effort: Low** | Improves scene language usability; writing task.

## Miscellaneous

- [ ] **Use `std::optional` for nullable types.** `lights_.clear()` and conditional checks could be cleaner with `std::optional<Light>`.
  - **Impact: Low** | **Effort: Low-Medium** | Improves code clarity; scattered refactor.

- [ ] **Replace raw arrays with `std::array`.** `sky[5]`, `faces[6]`, `q[4]` should be `std::array<Color, 5>`, etc.
  - **Impact: Low** | **Effort: Medium** | Improves type safety; moderate refactor of multiple files.

- [ ] **Use `constexpr` for compile-time constants.** Many magic numbers could be `constexpr` calculated.
  - **Impact: Low** | **Effort: Low-Medium** | Improves compile-time safety; scattered changes.

- [ ] **Handle file paths portably.** Using `fs::path` already, but ensure Windows/Linux path handling is consistent in asset loading.
  - **Impact: Low** | **Effort: Medium** | Improves robustness on Windows; requires testing on both platforms.

---

## Priority Guidance

**High Impact + Low Effort (Do First):**
- Replace magic numbers with named constants
- Remove commented-out code
- Separate concerns in drawInstance()
- Document World/zone state machine
- Document frame conventions

**High Impact + Medium Effort (Worth Doing):**
- Extract Sim struct
- Eliminate magic Frame transforms
- Decouple prop spawning (World state machine)
- Testable rendering architecture

**Medium Impact + Low Effort (Quick Wins):**
- Camera constants grouped
- Split drawInstance() into silhouette and lights
- Use std::optional

**Can Defer or Skip:**
- Decouple Canvas (nice-to-have abstraction)
- Performance micro-optimizations (profile first)
- Value-semantic Expr builder (working fine as-is)
