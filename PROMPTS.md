# The stage prompts

Each stage of A7 starts with ONE opening prompt to an AI tool.  Use one
continuing conversation for the whole assignment if you can, so that the
tool remembers the decisions it has already asked you about; the preambles
below mark where each stage begins.  If you start a new conversation for a
stage, its opening prompt must carry forward every decision already made.
The opening prompt begins with the preamble for that stage, copied exactly
from below, followed by your own specification, written by you.

For Stage 1 the specification is the MAPPING: the handout gives you the
optimizer's pseudocode, and the specification says, for each of the ten
questions in the handout's Section 4, which MyDB type, method or value
plays each role in that pseudocode (what T is, what C is, how "refers only
to the left" is decided, where A comes from, how getStats is computed, and
so on).  Pasting the pseudocode and saying "implement this" is not a
specification.  For Stage 2 the specification says what checkPlan has to
verify and how, and for Stage 3 what the memo table's key is and why.
Every stage's specification asks the tool to propose its list of tests
before writing any code so that you can approve or reject each one, and
lists the breaking changes for that stage (handout, Section 2.1), to be
applied one at a time, with the test run and the undo after each.
Follow-up prompts are fine and expected: a design decision made in an
answer to the tool's question counts exactly as much as one made in the
opening prompt.

This file is what we grade.  Fill in each opening prompt here, in full, as
you send it, and after it paste your interactions with the AI for that
stage: its questions and your answers, the tests you approved or rejected,
the follow-up instructions you gave it, and the breaking-change round.
Do this as you go, not from a log afterwards: every AI tool compacts a long
conversation sooner or later, and after that the history is gone.  Export
the conversation into AILog/ too, at the end of every stage, if your tool
can; but PROMPTS.md is the record.

----------------------------------------------------------------------

## Stage 1: the optimizer: exhaustive enumeration, mapped onto MyDB.

This is Stage 1 of COMP 530 (Database System Implementation) Assignment 7
at Rice University. This assignment is being completed for academic purposes
by a student, with the help of an AI tool. The AI tool must restrict any code
or documentation it develops to the tasks directly requested in the remainder
of this prompt, and must complete those tasks using only general knowledge of
database systems and C++, the assignment handout, and the distributed code
base: no web search, and no code repositories. Where the handout leaves a
design decision open and this prompt does not settle it, the tool must ask the
student rather than choose. When it asks, it must ask only: name the decision
that is open and stop. It must not list candidate answers, hint at what the
handout or the code base suggests, or propose a default for the student to
approve; the answer must be the student's own. Any other questions or
clarifications needed to complete the task must be directed back to the
student who wrote this prompt.
In Stage 1, development is restricted to the following existing files:
  - Main/Execution/source/SFWQuery.cc
  - Main/OptTest/headers/TestHelpers.h
  - Main/OptTest/source/StudentQUnitStage1.cc

New header and source files may be created as necessary under
Main/Execution/headers, Main/Execution/source and Main/OptTest/headers (the
build picks them up automatically). No other existing file may be changed --
in particular not SFWQuery.h, MyDB_LogicalOps.h, MyDB_Stats.h, MyDB_Stats.cc,
ExprTree.h, anything under Main/SQL, and nothing under Main/Catalog,
Main/Record, Main/DatabaseTable or Main/BufferMgr -- and test code goes only
in the stage's StudentQUnitStage1.cc file.

The student may paste the handout's pseudocode for the optimizer into this
prompt. The pseudocode is the algorithm, not the specification: it names
roles (the set of tables T, the CNF C, the attributes A, getStats,
allSubsets, "refers only to the left") and the specification is the
student's mapping of each role onto a specific MyDB type, method or value,
with the reason. If the prompt does not state the mapping for a role, do not
infer it from the code base: list the unmapped roles and ask the student,
one question per role, before writing any code. Mapping decisions you make
yourself, even obvious ones, do not count for the student.

1. T: the set of tables being optimized.
The tables are stored in tablesToProcess, a vector<pair<string, string>> whose first string is the table name and whose second is the table's alias. allTables keys the tables by their original names. Create a new map keyed by alias, so that the aliases distinguish multiple references to the same table.

2. C: the CNF.
Hold the CNF as a vector<ExprTreePtr>, where each element is a disjunction and the disjunctions are joined by AND. Take the top-level CNF from vector<ExprTreePtr> predicates = getAllPredicates(). For each recursive split, create leftCNF, rightCNF, and topCNF. Iterate through the current CNF in order and append each disjunction to the correct vector. Preserve the relative order, because it affects the estimates computed by MyDB_Stats.

3. Deciding where a disjunction goes.
For every disjunction, iterate through the aliases on each side and check whether the disjunction references them. If it references only the left side, add it to leftCNF. If it references only the right side, add it to rightCNF. If it references both, add it to topCNF. If it references no table, send it to the side containing the smallest alias in the current subproblem.

4. A: the required attributes.
Store the set of attributes in MyDB_SchemaPtr totSchema, with attribute names formatted as [alias]_[attributeName]. Take the top-level A from valuesToSelect (SELECT) and groupingClauses (GROUP BY). Create a recursive function to find the attributes referenced, and use the following calculations:
  leftAtts = atts(left) intersect (A union atts(topCNF))
  rightAtts = atts(right) intersect (A union atts(topCNF))
Use the alias and attribute order when creating schemas.

5. getStats: scan and join statistics.
For scans, construct MyDB_Stats from the aliased input table and call costSelection() with the current CNF. For joins, call costJoin() on the left child's statistics, passing topCNF and the right child's statistics. Preserve predicate order in both calls. Let the output schema handle projection.

6. allSubsets: enumerating the splits.
T represents the set of tables and T' is a subset of T. For each nonempty proper subset T', make T' the left side and T - T' the right side. Create a new map<string, MyDB_TablePtr> for each side, distribute the predicates into leftCNF, rightCNF, and topCNF, and call optimizeQueryPlan() recursively on both sides.

7. LogicalOps: constructors and output names.
Use MyDB_Table(name, storageLocation, totSchema) to create each output table specification. Name it from the aliases covered by the operator, in sorted order, prefixing each alias with its length to avoid ambiguous names. For example, use scan_1_o for a scan of o and join_1_c_1_o for a join covering c and o. Append .bin to the name for the storage location. Construct the ops as:
  LogicalTableScan(aliasedInput, outputTable, scanStats, scanCNF)
  LogicalJoin(leftPlan, rightPlan, outputTable, topCNF, joinStats)

8. Return value, cost accumulation, and top-level setup.
Have optimizeQueryPlan return pair<LogicalOpPtr, double>, where the first element is the cheapest plan and the second is its estimated cost. Calculate every candidate's cost and keep the plan with the lowest cost. Use a scan's estimated output tuple count as its cost. Compute a join's cost as leftCost + rightCost + joinStats->getTupleCount(). Before recursion, have the top-level optimizer build the alias-keyed table map, create the root schema from SELECT and GROUP BY, get the predicates from getAllPredicates(), and pass all three to the recursive optimizer.

9. Edge cases.
If there is no WHERE or ON, pass an empty predicate vector. If no predicate links the two sides, keep the split and treat the join as a cross product. If a table appears in FROM and WHERE but has no columns in SELECT or GROUP BY, still scan it and apply its predicates. Make its output schema empty only if nothing above the scan needs any of its columns, such as a join key. If the same table appears under two aliases, make a separate aliased copy for each so their columns can be distinguished.

10. Incrementing numCalls.
Increment numCalls once at the beginning of every call to the recursive optimizeQueryPlan, including leaf calls. Have the top-level optimizer only set up the recursion, and rely on the recursive calls in the split loop to increment the counter.

do stage 1 in prompts.md

Reading the code base (ExprTree, Table/Schema APIs) to check the Stage 1 mapping for gaps before proposing tests.

I read the Stage 1 prompt you wrote in PROMPTS.md, then SFWQuery.h/.cc, MyDB_LogicalOps.h, MyDB_Stats.*, ExprTree.h, MyDB_Table, the test files and Queries.h. I haven’t written any code yet. The prompt says to stop on open decisions and to get each test approved first.

Open decisions (your answers needed)
Equal costs: which candidate plan is kept when two candidates have the same cost.
Subset order: the order in which the nonempty proper subsets T′ are enumerated.
Schema alias order: your point 4 says “use the alias and attribute order when creating schemas.” It doesn’t say in what order the aliases themselves go.
Aliased copy: your points 1, 5 and 9 refer to an “aliased copy” of each table. They don’t say how that copy is produced.
Breaking changes: your specification doesn’t list the Stage 1 breaking changes (handout Section 2.1). I don’t have the handout, so please list them.
Proposed tests (approve or reject each)
Every expected cost below comes from Queries.h/Examples.sql, from arithmetic on myCat, or from comparing two ways of writing the same query.

#	Test	What it checks
1	E2 (already in the file)	cost 666801.67; plan is a single scan
2	E1	cost 1; single scan carrying all 3 predicates
3	M6	cost 5 (region’s tuple count); scan has no predicates; output schema is exactly r_r_name
4	M1	cost 155 = 25 + 5 + 25×5 by hand; root is a join with no predicates (cross product)
5	M2	cost 51 = 1 + 25 + 25 by hand; the region predicate sits at region’s scan
6	E3 and J3	both 500073.05: comma syntax and JOIN … ON give the same cost
7	E4 and J4	both 2610256.08 (three tables)
8	E5 and J5	both 1332082.22 (five tables)
9	E6 and J6	both 8317377.23
10	E7 and J7	both 15202520.98; o1/o2 and l1/l2 are scanned as separate aliases
11	M3	cost 35; the two-table OR predicate is placed at the join, not at a scan
12	M4	cost 10401; n’s scan outputs only n_n_nationkey (n_name is used only in WHERE)
13	M5	cost 155929.53; scans named scan_2_c1 and scan_2_c2, root named join_2_c1_2_c2
14	M7	cost 2000405 (NOT and arithmetic predicates on one table)
15	M8 and M9	both 831046.33
16	numCalls	my hand count from your points 6 and 10 gives 5 calls for M1 (2 tables) and 37 for E4 (3 tables)
17	E3 structure	root schema is exactly l_l_shipmode; root named join_1_l_1_o; storage location ends in .bin
18	Cost sum, all 21 examples	the returned cost equals the sum of tuple counts over every op in the plan; each alias is scanned exactly once (I’d add a small tree-walk helper to TestHelpers.h)
19	E3 predicate placement	o’s scan has only o_orderstatus; l’s scan has its 5 predicates in getAllPredicates() order; the join has only the equijoin
20	Predicate with no table	nation × region where (1 = 1): cost 155, the same as M1, and the predicate sits at n’s scan (“n” is the smaller alias). This is only possible if the parser and check() accept that query.
Once you’ve answered decisions 1–5 and approved tests, I’ll write the optimizer in SFWQuery.cc and the approved tests. Then I’ll run the breaking-change round: apply one change, run the tests, undo it, and repeat.

I haven’t changed PROMPTS.md. The handout says you fill in the record yourself as you go, so paste these questions and the test list, with your answers, under the Stage 1 section.

Equal costs: Keep the first candidate. Replace it only if the new candidate’s cost is strictly lower.
Subset order: Sort the aliases lexicographically, assign bit positions in that order, and enumerate masks from 1 through 2^n - 2 in ascending order. The selected aliases form \(T'\), the left side. Its complement forms the right side.
Schema alias order: Visit aliases in lexicographic order. Within each alias, visit attributes in their original schema order and include only the attributes needed by that operator’s output.
Aliased copy: Look up the base table by its catalog name and call baseTable->alias(queryAlias). Use the returned copy as the scan input. For orders AS o, o_orderkey becomes o_o_orderkey. A self-join gets a separate copy for each alias.
Stage 1 breaking changes: Two candidate mutations are push a predicate that references both children into the left child and omit the right child’s cost when comparing candidate plans. Section 2.1 gives the first as an example and requires at least two per stage. The handout requires the submitted mutation list to be your own.
I approve tests 1–20 with two clarifications. For test 16, assert the exact call counts with memoization off and reset the counter before each query. For tests 17 and 20, assert the exact join name and placement of (1 = 1) only if they follow from the naming and constant-predicate rules in my Stage 1 specification. Otherwise, check that the name follows the specified convention and that the predicate appears exactly once. Proceed with Stage 1.

Test 17 (join_1_l_1_o) and test 20’s placement at n’s scan both follow from your naming and constant-predicate rules, so I’m writing exact assertions for them and then the optimizer.

Ran 2 commands, edited SFWQuery.cc
Costs match on E1, E3 and J4. The “does NOT check” failures are expected: checkPlan is still the Stage 2 stub that returns false. Now checking every example’s cost via the database binary.

All 21 example costs match Examples.sql. Next, the helpers and tests.

All 99 assertions pass. Now the breaking-change round: I apply each of your two mutations alone, run the tests, then undo it.

Mutation 1 is caught: 20 failed assertions across tests 6–13, 15, 18 and 19. Now mutation 2.

Stage 1 is done: the optimizer is written and all 20 approved tests pass (99 of 99 assertions). Both of your breaking changes were caught by the tests and then undone.

The optimizer is in SFWQuery.cc, and each part follows one of your mapping answers or one of the five decisions you settled:

Top level: puts each table under its alias using alias(queryAlias), builds the root schema from SELECT and GROUP BY (aliases in lexicographic order, attributes in their original order), and passes getAllPredicates() to the recursion.
Recursive step: increments numCalls first. With one table it builds a scan, costs it with costSelection on the current predicate list, and uses the scan’s tuple count as its cost.
Splits: tries the masks 1 through 2^n − 2 over the sorted aliases. Each predicate goes left, right or to the join, and keeps its order. A predicate that names no table goes to the side holding the smallest alias.
Child schemas: each side gets its own tables’ attributes that are needed above it or by the join’s predicates.
Cost and choice: a join costs left + right + costJoin(...). A later candidate replaces the current best only if it is strictly cheaper.
Names: output tables are named like scan_1_o and join_1_l_1_o, stored at the name plus .bin.
Tests: all 21 example costs match Examples.sql. The tree-walk helpers for tests 10–13 and 17–20 are in TestHelpers.h. Per your clarifications:

Test 16 resets the counter before each query, runs with memoization off, and expects exactly 5 calls for M1 and 37 for E4.
Test 17’s name join_1_l_1_o and test 20’s placement at n’s scan both follow from your rules, so both are exact checks.
Breaking changes (each applied alone, tests run, then undone; I confirmed the code was restored byte for byte and passes again):

Mutation	Failed assertions	Caught by	Not caught by
1. A predicate on both children goes into the left child	20 of 99	6–13, 15, 18, 19	1–5, 14, 16, 17, 20
2. Right child’s cost left out when comparing plans	10 of 99	7–10, 15 (3+ tables)	every two-table test, and test 18
Mutation 2 got past every two-table query, which is worth a line in your reflection. Test 18 also missed it, because the cost returned was still the correct sum for the plan that was chosen.

Instructor tests: in optUnitTest, tests 1–3 now get the right costs. They still fail at the “plan checks” step because checkPlan is still the Stage 2 placeholder that always returns false.

I haven’t changed PROMPTS.md. Paste this round (my questions, your answers, the approved tests and the breaking-change results) under the Stage 1 section yourself, and export the conversation to AILog/.


Commit the working tree changes with a sensible message. dont inclide any claude messages. do not attach any credits from you.

Showed working tree status
Committing the tracked changes only. The untracked .o files, binaries and generated parser sources are build output, so I’m leaving them out.

Committed tracked changes without attribution
The Stage 1 work is committed as 2742e46 on main, titled “Stage 1: exhaustive-enumeration optimizer and tests”. The message has no Claude text, co-author line or credits.

The commit has five files:

the optimizer in SFWQuery.cc
the helpers in TestHelpers.h
tests 2–20 in StudentQUnitStage1.cc
your PROMPTS.md edits
the deletion of stage3.txt
I left out the untracked build output: the .o files, the Build/bin binaries, .sconsign.dblite, and the generated Lexer.c, Parser.c and Parser.h. Nothing has been pushed.

The commit author is YinWahYip <yyip@villanova.edu>, taken from your git config. If that’s not the identity you want on Rice coursework, it’s worth changing before you push.
----------------------------------------------------------------------

## Stage 2: checkPlan: is this plan a correct plan for this query, correctly costed?

This is Stage 2 of COMP 530 (Database System Implementation) Assignment 7
at Rice University. This assignment is being completed for academic purposes
by a student, with the help of an AI tool. The AI tool must restrict any code
or documentation it develops to the tasks directly requested in the remainder
of this prompt, and must complete those tasks using only general knowledge of
database systems and C++, the assignment handout, and the distributed code
base: no web search, and no code repositories. Where the handout leaves a
design decision open and this prompt does not settle it, the tool must ask the
student rather than choose. When it asks, it must ask only: name the decision
that is open and stop. It must not list candidate answers, hint at what the
handout or the code base suggests, or propose a default for the student to
approve; the answer must be the student's own. Any other questions or
clarifications needed to complete the task must be directed back to the
student who wrote this prompt.
In Stage 2, development is restricted to the following existing files:
  - Main/Execution/source/PlanChecker.cc
  - Main/OptTest/headers/TestHelpers.h
  - Main/OptTest/source/StudentQUnitStage2.cc

New header and source files may be created as necessary under
Main/Execution/headers, Main/Execution/source and Main/OptTest/headers (the
build picks them up automatically). No other existing file may be changed --
in particular not SFWQuery.cc (Stage 1 is closed), SFWQuery.h,
MyDB_LogicalOps.h, MyDB_Stats.h, MyDB_Stats.cc, ExprTree.h, anything under
Main/SQL, and nothing under Main/Catalog, Main/Record, Main/DatabaseTable or
Main/BufferMgr -- and test code goes only in the stage's
StudentQUnitStage2.cc file.

As in Stage 1, the handout gives the what; the design (what checkPlan
verifies and how, or what the memo table's key is and why) must come from
the student. Where this prompt does not say, ask; do not guess.

<your specification for Stage 2 goes here>

<your interactions with the AI for Stage 2 go here, as they happen>

----------------------------------------------------------------------

## Stage 3: memoization in the optimizer.

This is Stage 3 of COMP 530 (Database System Implementation) Assignment 7
at Rice University. This assignment is being completed for academic purposes
by a student, with the help of an AI tool. The AI tool must restrict any code
or documentation it develops to the tasks directly requested in the remainder
of this prompt, and must complete those tasks using only general knowledge of
database systems and C++, the assignment handout, and the distributed code
base: no web search, and no code repositories. Where the handout leaves a
design decision open and this prompt does not settle it, the tool must ask the
student rather than choose. When it asks, it must ask only: name the decision
that is open and stop. It must not list candidate answers, hint at what the
handout or the code base suggests, or propose a default for the student to
approve; the answer must be the student's own. Any other questions or
clarifications needed to complete the task must be directed back to the
student who wrote this prompt.
In Stage 3, development is restricted to the following existing files:
  - Main/Execution/source/SFWQuery.cc
  - Main/OptTest/headers/TestHelpers.h
  - Main/OptTest/source/StudentQUnitStage3.cc

New header and source files may be created as necessary under
Main/Execution/headers, Main/Execution/source and Main/OptTest/headers (the
build picks them up automatically). No other existing file may be changed --
in particular not PlanChecker.cc (Stage 2 is closed), SFWQuery.h,
MyDB_LogicalOps.h, MyDB_Stats.h, MyDB_Stats.cc, ExprTree.h, anything under
Main/SQL, and nothing under Main/Catalog, Main/Record, Main/DatabaseTable or
Main/BufferMgr -- and test code goes only in the stage's
StudentQUnitStage3.cc file.

As in Stage 1, the handout gives the what; the design (what checkPlan
verifies and how, or what the memo table's key is and why) must come from
the student. Where this prompt does not say, ask; do not guess.

<your specification for Stage 3 goes here>

<your interactions with the AI for Stage 3 go here, as they happen>

----------------------------------------------------------------------
