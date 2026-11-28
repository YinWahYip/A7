16. What is the key of the memo table?

Use a vector<string> containing the table aliases in sorted order. A set of aliases is enough within one query because the Stage 1 rules make the predicates and required attributes depend on which aliases are in the subset.

Every predicate whose referenced aliases are all inside the subset gets pushed into it, in the original relative order. A constant-only predicate follows the query’s smallest alias, so it reaches a subset exactly when that subset contains that alias. The subset must output the columns from SELECT and GROUP BY that belong to it, plus its columns used by predicates that also reference aliases outside it. Those requirements are the same regardless of how the recursion reached the subset.

17. What is the value in the memo table?

Store the same pair<LogicalOpPtr, double> that the recursive optimizer returns. The first element is the cheapest plan for the subset, including its output schema and statistics. The second is the total estimated cost of that plan. When memoization is on, check the cache before incrementing numCalls. Return the stored pair on a hit. On a miss, increment numCalls, compute the result, and cache it. When memoization is off, skip cache reads and writes and count every recursive call.

18. When is the memo table created and emptied?

Create an empty memo table for each top-level optimizeQueryPlan call, share it across that call’s recursion, and discard it when the top-level call returns. Two queries can use the same aliases while referring to different base tables, predicates, or output columns. Reusing the cache across queries could return a plan and cost computed for the previous query.

The local optimizer is still a Stage 1 stub, so Stage 3 can be specified from this checkout, but it needs the working Stage 1 implementation before memoization can be added and tested. The starter Stage 3 test expects E4 to take exactly seven recursive calls that compute a result with memoization enabled, one for each nonempty subset of its three aliases.