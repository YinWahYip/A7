#ifndef SFW_QUERY_CC
#define SFW_QUERY_CC

#include "ParserTypes.h"
#include <iostream>
#include <map>
#include <set>

// The query optimizer: Stage 1 (the exhaustive enumeration algorithm) and Stage 3 (memoization).
// Your code goes in this file.  The interface, with comments, is in headers/SFWQuery.h; the
// algorithm is in the handout; the plan data structures are in MyDB_LogicalOps.h, and the
// costing is done for you by MyDB_Stats (MyDB_Stats.h, MyDB_Stats.cc).

// the number of calls to the recursive step that did their own work (that is, were not
// answered from the memo table).  Increment numCalls at the start of every such call
static long numCalls = 0;
long SFWQuery :: getNumCalls () {return numCalls;}
void SFWQuery :: resetNumCalls () {numCalls = 0;}

// Stage 3: the memo table.  Key: the subset's aliases, in sorted order.  Within one query the
// predicates pushed into a subset and the attributes it must output depend only on which aliases
// are in it, so the aliases alone identify the subproblem.  Value: exactly what the recursive step
// returns for that subset, the cheapest plan (with its output schema and statistics) and its
// total cost
typedef map <vector <string>, pair <LogicalOpPtr, double>> MemoTable;

// the memo table of the top-level optimizeQueryPlan () call in progress (nullptr if there is
// none).  Each top-level call creates an empty table, points this at it for the duration of its
// recursion, and discards it on return, so no entry ever outlives the query it was computed for:
// two queries can use the same aliases for different tables, predicates or output columns
static MemoTable *currentMemo = nullptr;

// installs a fresh, empty memo table for one top-level call and restores the previous pointer
// when the call returns (normally or by an exception)
struct MemoScope {
	MemoTable table;
	MemoTable *saved;
	MemoScope () : saved (currentMemo) {currentMemo = &table;}
	~MemoScope () {currentMemo = saved;}
};

// collects, recursively, the plan name ([alias]_[attributeName], see ExprTree :: getId ()) of
// every attribute referenced anywhere in the expression
static void collectAtts (ExprTreePtr expr, set <string> &atts) {
	if (expr == nullptr)
		return;
	if (expr->isId ()) {
		atts.insert (expr->getId ());
		return;
	}
	for (ExprTreePtr c : {expr->getLHS (), expr->getRHS (), expr->getChild ()})
		collectAtts (c, atts);
}

// builds the schema holding exactly those attributes of the given (aliased) tables that are in
// needed: aliases in lexicographic order (the map's order), and within each alias the attributes
// in their original schema order
static MyDB_SchemaPtr buildSchema (map <string, MyDB_TablePtr> &tables, set <string> &needed) {
	MyDB_SchemaPtr res = make_shared <MyDB_Schema> ();
	for (auto &t : tables)
		for (auto &att : t.second->getSchema ()->getAtts ())
			if (needed.count (att.first) > 0)
				res->appendAtt (att);
	return res;
}

// the name of an op's output table: the prefix ("scan" or "join"), then every alias the op
// covers, in lexicographic order (the map's order), each prefixed with its length: for example,
// scan_1_o, or join_1_c_1_o
static string opName (string prefix, map <string, MyDB_TablePtr> &tables) {
	string res = prefix;
	for (auto &t : tables)
		res += "_" + to_string (t.first.size ()) + "_" + t.first;
	return res;
}

// builds and optimizes a logical query plan for a SFW query, returning the logical query plan
// and its cost.  allTables is every table in the database, by table NAME; the query's tables
// are in tablesToProcess as (name, alias) pairs, and its predicates in getAllPredicates ()
pair <LogicalOpPtr, double> SFWQuery :: optimizeQueryPlan (map <string, MyDB_TablePtr> &allTables) {

	// T: the query's tables, keyed by alias; each is a separate aliased copy of the base table,
	// so that o_orderkey in "orders AS o" becomes o_o_orderkey, and a self-join gets one copy
	// per alias
	map <string, MyDB_TablePtr> aliasedTables;
	for (auto &t : tablesToProcess)
		aliasedTables[t.second] = allTables[t.first]->alias (t.second);

	set <string> formattedAtts;
	for (const auto &t : aliasedTables) {
		for (const auto &att : t.second->getSchema ()->getAtts ()) {
			if (!formattedAtts.insert (att.first).second) {
				cerr << "optimizeQueryPlan: attribute name collision: " << att.first << "\n";
				return {nullptr, -1};
			}
		}
	}

	// A: the attributes referenced by the SELECT and GROUP BY clauses
	set <string> needed;
	for (auto &e : valuesToSelect)
		collectAtts (e, needed);
	for (auto &e : groupingClauses)
		collectAtts (e, needed);
	MyDB_SchemaPtr totSchema = buildSchema (aliasedTables, needed);

	// C: every predicate, ON conditions first, then WHERE, in order (empty if there are none)
	vector <ExprTreePtr> predicates = getAllPredicates ();

	// a new, empty memo table for this query only, shared by its whole recursion and discarded
	// when this call returns
	MemoScope memo;
	return optimizeQueryPlan (aliasedTables, totSchema, predicates);
}

// the recursive step
pair <LogicalOpPtr, double> SFWQuery :: optimizeQueryPlan (map <string, MyDB_TablePtr> &allTables,
	MyDB_SchemaPtr totSchema, vector <ExprTreePtr> &allDisjunctions) {

	// Stage 3: with memoization on (and a top-level call in progress), look the subset up before
	// counting the call: a hit returns the stored pair and is not work.  With it off, the memo
	// table is neither read nor written, and every call counts
	bool useMemo = memoize && currentMemo != nullptr;
	vector <string> memoKey;
	if (useMemo) {
		for (auto &t : allTables)
			memoKey.push_back (t.first);	// the map's order: sorted
		auto hit = currentMemo->find (memoKey);
		if (hit != currentMemo->end ())
			return hit->second;
	}

	numCalls++;

	// a miss: whatever this call computes is cached under its subset before it is returned
	auto remember = [&] (pair <LogicalOpPtr, double> result) {
		if (useMemo)
			(*currentMemo)[memoKey] = result;
		return result;
	};

	// one table: scan it, applying every predicate in the current CNF.  Its cost is its
	// estimated output tuple count
	if (allTables.size () == 1) {
		MyDB_TablePtr input = allTables.begin ()->second;
		MyDB_StatsPtr scanStats = make_shared <MyDB_Stats> (input)->costSelection (allDisjunctions);
		string name = opName ("scan", allTables);
		MyDB_TablePtr outputTable = make_shared <MyDB_Table> (name, name + ".bin", totSchema);
		LogicalOpPtr scan = make_shared <LogicalTableScan> (input, outputTable, scanStats, allDisjunctions);
		return remember (make_pair (scan, scanStats->getTupleCount ()));
	}

	// the aliases, sorted lexicographically (the map's order); bit i of a mask is aliases[i]
	vector <string> aliases;
	for (auto &t : allTables)
		aliases.push_back (t.first);
	size_t n = aliases.size ();
	string smallestAlias = aliases[0];

	// the attributes needed above this op
	set <string> aboveAtts;
	for (auto &att : totSchema->getAtts ())
		aboveAtts.insert (att.first);

	LogicalOpPtr bestPlan = nullptr;
	double bestCost = 0;

	// every nonempty proper subset T' (masks 1 to 2^n - 2, ascending) is the left side, and its
	// complement T - T' is the right side
	unsigned long long lastMask = (1ULL << n) - 2;
	for (unsigned long long mask = 1; mask <= lastMask; mask++) {

		map <string, MyDB_TablePtr> leftTables, rightTables;
		for (size_t i = 0; i < n; i++) {
			if ((mask >> i) & 1)
				leftTables[aliases[i]] = allTables[aliases[i]];
			else
				rightTables[aliases[i]] = allTables[aliases[i]];
		}

		// distribute the disjunctions, keeping their relative order
		vector <ExprTreePtr> leftCNF, rightCNF, topCNF;
		for (auto &d : allDisjunctions) {
			bool refLeft = false, refRight = false;
			for (auto &t : leftTables)
				if (d->referencesTable (t.first))
					refLeft = true;
			for (auto &t : rightTables)
				if (d->referencesTable (t.first))
					refRight = true;

			if (refLeft && refRight)
				topCNF.push_back (d);
			else if (refLeft)
				leftCNF.push_back (d);
			else if (refRight)
				rightCNF.push_back (d);
			else if (leftTables.count (smallestAlias) > 0)
				leftCNF.push_back (d);
			else
				rightCNF.push_back (d);
		}

		// leftAtts = atts (left) intersect (A union atts (topCNF)), and the same on the right
		set <string> needed = aboveAtts;
		for (auto &d : topCNF)
			collectAtts (d, needed);
		MyDB_SchemaPtr leftSchema = buildSchema (leftTables, needed);
		MyDB_SchemaPtr rightSchema = buildSchema (rightTables, needed);

		pair <LogicalOpPtr, double> left = optimizeQueryPlan (leftTables, leftSchema, leftCNF);
		pair <LogicalOpPtr, double> right = optimizeQueryPlan (rightTables, rightSchema, rightCNF);

		MyDB_StatsPtr joinStats = left.first->getStats ()->costJoin (topCNF, right.first->getStats ());
		double cost = left.second + right.second + joinStats->getTupleCount ();

		// keep the first candidate; replace it only by a strictly cheaper one
		if (bestPlan == nullptr || cost < bestCost) {
			string name = opName ("join", allTables);
			MyDB_TablePtr outputTable = make_shared <MyDB_Table> (name, name + ".bin", totSchema);
			bestPlan = make_shared <LogicalJoin> (left.first, right.first, outputTable, topCNF, joinStats);
			bestCost = cost;
		}
	}

	return remember (make_pair (bestPlan, bestCost));
}

#endif
