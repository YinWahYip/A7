1. What holds the set of tables T?

The recursive overload takes a map<string, MyDB_TablePtr> keyed by query alias. The public overload receives the catalog map keyed by base table name. For each (tableName, alias) from getTables(), look up allTables.at(tableName), call alias(alias) on that table, and store the copy under the alias. Two references to orders as o1 and o2 then become separate entries, each with its own qualified columns.

2. What holds the CNF C, and why does its order matter?

Use a vector<ExprTreePtr>, with one disjunction per entry. The top-level vector comes from getAllPredicates(), which puts the ON predicates in join order, followed by the WHERE predicates. Split it by walking the vector once and appending each whole disjunction to its destination. The relative order affects the cost because costJoin() uses the first top-level equality it encounters, and costSelection() processes predicates from the back, updating the statistics after each one.

3. How do you decide where a disjunction goes?

For each disjunction, call referencesTable(alias) on the aliases in each side. If it references only the left, append it to leftCNF. If it references only the right, append it to rightCNF. If it references both, append it to topCNF. For a constant-only predicate such as 1 < 2, choose the side containing the lexicographically smallest alias in the current subproblem. This sends it to exactly one scan and keeps that destination consistent across different split orders.

4. What holds the required attributes A?

The recursive overload represents A as MyDB_SchemaPtr totSchema, with one (qualifiedName, type) entry per required column. At the root, take the union of the columns referenced by getValuesToSelect() and getGroupingClauses(). Walk the expression trees through getLHS(), getRHS(), and getChild(), and use getId() at identifier nodes. For example, o.o_orderkey becomes o_o_orderkey. For each split, add the columns referenced by topCNF to the current required names, then intersect that set with each side’s schemas. Copy the matching name and type pairs into leftAtts and rightAtts without duplicates.

5. How are scan and join statistics computed?

For a scan, call MyDB_Stats(aliasedInput).costSelection(allDisjunctions). Construct the initial statistics from the full aliased input so the cost model can look up columns used only by scan predicates. For a join, call leftPlan->getStats()->costJoin(topCNF, rightPlan->getStats()). Store the returned MyDB_StatsPtr on the operator. The output table’s schema represents the projection, and the supplied statistics API handles the estimates.

6. How are all splits enumerated?

Traverse the aliases in map order and recursively enumerate subsets by either including or excluding each alias from the left side. Skip the empty subset and the full subset. Build the right side as the complement. Each remaining subset defines one ordered split, so both orientations are considered. Recurse on both child problems and retain the first minimum-cost candidate by updating the best plan only on a strict improvement.

7. What goes into the logical operator constructors?

The scan constructor takes LogicalTableScan(aliasedInput, outputTable, scanStats, scanCNF). The join constructor takes LogicalJoin(leftPlan, rightPlan, outputTable, topCNF, joinStats). At either node, create the output with MyDB_Table(name, storageLocation, totSchema). Use deterministic temporary names that encode the aliases covered by the node, for example scan_1_o and join_1_c_1_o, where each alias is prefixed by its length. Use the same name with .bin appended as the temporary storage location. MyDB_Table::alias() preserves the base table’s name and prefixes its schema columns, so the scan input and its temporary output are separate objects.

8. What comes back, and what does the public overload do first?

Return pair<LogicalOpPtr, double>. The plan carries its output statistics, accessible through getStats(). A scan’s cost is its estimated output tuple count. A join’s cost is leftCost + rightCost + joinStats->getTupleCount(). The public overload builds the alias-keyed table map, constructs the root schema from SELECT and GROUP BY, gets the predicate vector from getAllPredicates(), and passes those three values to the recursive overload.

9. How are the edge cases handled?
- No WHERE clause. Use whatever ON predicates are present. If there are none, pass an empty vector.
- Two tables with no predicate linking them. Push any single-table predicates down and pass an empty join CNF to costJoin(). It estimates the cross product from the two child tuple counts.
- A table appears in FROM and WHERE but contributes no SELECT or GROUP BY columns. Keep the table in the plan. Its scan still applies its predicates using the full input schema. Its output schema may be empty if no operator above it needs any of its columns.
- The same table appears under two aliases. Look up the base table twice and make a separate aliased copy for each reference. Predicate matching and attribute names use the alias, so each reference gets its own scan.

10. Where is numCalls incremented?
Increment it once at the start of the recursive overload, before checking whether the call is a one-table scan or a multi-table join problem. Every recursive invocation does work in Stage 1, including the leaves. The public overload performs setup and delegates. The existing callers use resetNumCalls() when they need a fresh count for a query.