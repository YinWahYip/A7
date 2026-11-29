16. What is the key of the memo table?

Use a vector<string> containing the table aliases in sorted order. A set of aliases is enough within one query because the Stage 1 rules make the predicates and required attributes depend on which aliases are in the subset.

Every predicate whose referenced aliases are all inside the subset gets pushed into it, in the original relative order. A constant-only predicate follows the query’s smallest alias, so it reaches a subset exactly when that subset contains that alias. The subset must output the columns from SELECT and GROUP BY that belong to it, plus its columns used by predicates that also reference aliases outside it. Those requirements are the same regardless of how the recursion reached the subset.

17. What is the value in the memo table?

Store the same pair<LogicalOpPtr, double> that the recursive optimizer returns. The first element is the cheapest plan for the subset, including its output schema and statistics. The second is the total estimated cost of that plan. When memoization is on, check the cache before incrementing numCalls. Return the stored pair on a hit. On a miss, increment numCalls, compute the result, and cache it. When memoization is off, skip cache reads and writes and count every recursive call.

18. When is the memo table created and emptied?

Create an empty memo table for each top-level optimizeQueryPlan call, share it across that call’s recursion, and discard it when the top-level call returns. Two queries can use the same aliases while referring to different base tables, predicates, or output columns. Reusing the cache across queries could return a plan and cost computed for the previous query.

Design 8 tests for Stage 3. Verify that memoization preserves Stage 1’s plan and cost, including its tie-breaking. Check that E4 takes exactly 7 calls with memoization and 37 without, that queries using the same aliases get separate caches, and that a memoized plan passes the Stage 2 checker. Present the proposed tests and wait for my approval before implementing any of them. Report all results, especially failures.

Stage 3 breaking changes

After the approved tests pass, apply each breaking change one at a time. Make the change, run all test suites, and report which tests passed and which failed. Undo the change and confirm that the tests pass again before applying the next one.
1. Move the numCalls increment before the cache lookup so cache hits are counted as work. The E4 test should catch this because it expects exactly 7 calls with memoization enabled.
2. Keep the memo table across top-level optimizer calls. Run two queries with the same aliases but different required output columns. The second query should get its own plan. A stale cache entry would return the first query’s output schema.





