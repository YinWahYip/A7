1. T: What holds the set of tables being optimized?

The tables are stored as vector<pair<string, string>> tablesToProcess. The first string is the table name and the second is the table’s alias. The tables are keyed by their original names inside allTables. Create a new map keyed by alias. The aliases distinguish multiple references to the same table.

2. C: What holds the CNF, where does it come from, and why does order matter?

CNF is held by vector<ExprTreePtr>. Each element is a disjunction, and the disjunctions are joined by AND. The top-level CNF comes from vector<ExprTreePtr> predicates = getAllPredicates(). For each recursive split, create leftCNF, rightCNF, and topCNF. Iterate through the current CNF in order and append each disjunction to the correct vector. Preserve the relative order because it affects the estimates computed by MyDB_Stats.

3. How do you decide where a disjunction goes?

For every disjunction, iterate through the aliases on each side and check whether the disjunction references them. If it references only the left side, add it to leftCNF. If it references only the right side, add it to rightCNF. If it references both, add it to topCNF. If it references no table, send it to the side containing the smallest alias in the current subproblem.

4. A: What holds the required attributes, and how are they computed?

The set of attributes is stored in MyDB_SchemaPtr totSchema. The attribute names are formatted as [alias]_[attributeName]. Top-level A comes from valuesToSelect (SELECT) and groupingClauses (GROUP BY). Create a recursive function to find the attributes referenced and use the following calculations.

leftAtts = atts(left) intersect (A union atts(topCNF))
rightAtts = atts(right) intersect (A union atts(topCNF))

Use the alias and attribute order when creating schemas.

5. getStats: How are scan and join statistics computed?

For scans, construct MyDB_Stats from the aliased input table and call costSelection() with the current CNF. For joins, call costJoin() on the left child’s statistics, passing topCNF and the right child’s statistics. Preserve predicate order in both calls. The output schema handles projection.

6. allSubsets: How are the splits enumerated?

T represents the set of tables and T' is a subset of T. For each nonempty proper subset T', the left side is T' and the right side is T - T'. Create a new map<string, MyDB_TablePtr> for each side and distribute the predicates into leftCNF, rightCNF, and topCNF. Call optimizeQueryPlan() recursively on both sides.

7. LogicalOps: What goes into the constructors, and how are outputs named?

Use MyDB_Table(name, storageLocation, totSchema) to create each output table specification. Use the aliases covered by the operator, in sorted order, and prefix each alias with its length to avoid ambiguous names. For example, use scan_1_o for a scan of o and join_1_c_1_o for a join covering c and o. Append .bin to the name for the storage location.

LogicalTableScan(aliasedInput, outputTable, scanStats, scanCNF)
LogicalJoin(leftPlan, rightPlan, outputTable, topCNF, joinStats)

8. What comes back, how is cost accumulated, and what does the top-level optimizer do before recursion?

optimizeQueryPlan returns pair<LogicalOpPtr, double>. The first element is the cheapest plan, and the second is its estimated cost. Calculate every candidate’s cost and keep the plan with the lowest cost. A scan’s cost is its estimated output tuple count. A join’s cost is leftCost + rightCost + joinStats->getTupleCount(). Before recursion, the top-level optimizer builds the alias-keyed table map, creates the root schema from SELECT and GROUP BY, gets the predicates from getAllPredicates(), and passes all three to the recursive optimizer.

9. How are the edge cases handled?

If there is no WHERE or ON, pass an empty predicate vector. If no predicate links the two sides, keep the split and treat the join as a cross product. If a table appears in FROM and WHERE but has no columns in SELECT or GROUP BY, still scan it and apply its predicates. Its output schema is empty only if nothing above the scan needs any of its columns, such as a join key. If the same table appears under two aliases, make a separate aliased copy for each so their columns can be distinguished.

10. Where is numCalls incremented?

Increment numCalls once at the beginning of every call to the recursive optimizeQueryPlan, including leaf calls. The top-level optimizer only sets up the recursion, and the split loop relies on the recursive calls to increment the counter.