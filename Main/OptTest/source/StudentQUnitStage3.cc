/****************************************************
** COMP 530 A7 -- Stage 3 tests: memoization       **
**                                                 **
** This file is yours (well, your AI's).  Rules:   **
**  - every test is a case in the switch below,    **
**    numbered from 1, each ending in              **
**    FALLTHROUGH_INTENDED; if (runOne) break;     **
**  - every test prints "TEST N..." first and can  **
**    run on its own                               **
**  - expected costs come from Examples.sql (or    **
**    Queries.h), from arithmetic you can check by **
**    hand on the catalog's statistics, or from    **
**    comparing two ways of writing the same       **
**    query; never from running the code under     **
**    test and pasting what it printed             **
**  - helpers go in headers/TestHelpers.h or a new **
**    header under headers/; test code goes only   **
**    in this file                                 **
**                                                 **
**   studentUnitTestStage3          run all        **
**   studentUnitTestStage3 N        start from N   **
**   studentUnitTestStage3 N only   run N and stop **
****************************************************/

#include "QUnit.h"
#include "Queries.h"
#include "TestHelpers.h"
#include <iostream>
#include <map>
#include <set>

#define FALLTHROUGH_INTENDED do {} while (0)

static bool runOne = false;

int main (int argc, char *argv[]) {
	int start = 1;
	if (argc > 1 && argv[1][0] >= '0' && argv[1][0] <= '9') {
		start = atoi (argv[1]);
	}
	if (argc > 2 && string (argv[2]) == "only") {
		runOne = true;
		cout << "running only test " << start << endl;
	} else {
		cout << "start from test " << start << endl;
	}

	QUnit::UnitTest qunit (cerr, QUnit::normal);
	map <string, MyDB_TablePtr> allTables = loadCatalog ("myCat");

	switch (start) {

	case 1:
	{
		// an example of the format: E4 (three tables) with and without memoization must give
		// the same cost, and memoization must cut the number of calls to the recursive step.
		// Three tables have 7 non-empty subsets, so a memoized optimizer makes 7 calls
		cout << "TEST 1...E4 with and without memoization..." << flush;
		Optimized with (allTables, query ("E4").sql, true);
		Optimized without (allTables, query ("E4").sql, false);
		QUNIT_IS_TRUE (with.ok () && without.ok ());
		if (with.ok () && without.ok ()) {
			cout << with.calls << " calls with, " << without.calls << " without" << endl;
			QUNIT_IS_TRUE (closeEnough (with.cost, without.cost, 1e-6));
			QUNIT_IS_TRUE (with.calls == 7);
			QUNIT_IS_TRUE (without.calls > with.calls);
		}
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 2:
	{
		// exact call counts.  With memoization, each nonempty subset of the n aliases is computed
		// once and a cache hit is not counted: 2^n - 1, so 1 for M6, 3 for M1, 7 for E4.  Without
		// it, f(1) = 1 and f(n) = 1 + 2 * sum over k = 1 .. n-1 of C(n, k) * f(k):
		// f(2) = 1 + 2 * 2 * 1 = 5, f(3) = 1 + 2 * (3 * 1 + 3 * 5) = 37
		cout << "TEST 2...exact call counts with and without memoization..." << flush;
		Optimized m6With (allTables, query ("M6").sql, true);
		Optimized m6Without (allTables, query ("M6").sql, false);
		Optimized m1With (allTables, query ("M1").sql, true);
		Optimized m1Without (allTables, query ("M1").sql, false);
		Optimized e4With (allTables, query ("E4").sql, true);
		Optimized e4Without (allTables, query ("E4").sql, false);
		QUNIT_IS_TRUE (m6With.ok () && m6Without.ok () && m1With.ok () && m1Without.ok () &&
			e4With.ok () && e4Without.ok ());
		cout << "M6 " << m6With.calls << "/" << m6Without.calls << " (expected 1/1), M1 "
			<< m1With.calls << "/" << m1Without.calls << " (expected 3/5), E4 "
			<< e4With.calls << "/" << e4Without.calls << " (expected 7/37)" << endl;
		QUNIT_IS_EQUAL (m6With.calls, 1L);
		QUNIT_IS_EQUAL (m6Without.calls, 1L);
		QUNIT_IS_EQUAL (m1With.calls, 3L);
		QUNIT_IS_EQUAL (m1Without.calls, 5L);
		QUNIT_IS_EQUAL (e4With.calls, 7L);
		QUNIT_IS_EQUAL (e4Without.calls, 37L);
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 3:
	{
		// every example: the memoized cost is the cost in Examples.sql, and the same as the cost
		// without memoization
		cout << "TEST 3...memoized cost matches Examples.sql, every example..." << flush;
		int good = 0;
		for (auto &q : allQueries ()) {
			Optimized with (allTables, q.sql, true);
			Optimized without (allTables, q.sql, false);
			if (!with.ok () || !without.ok ()) {
				cout << "\n  " << q.name << " could not optimize" << flush;
				continue;
			}
			if (closeEnough (with.cost, q.cost, 1e-6) && closeEnough (with.cost, without.cost, 1e-6))
				good++;
			else
				cout << "\n  " << q.name << ": " << with.cost << " with, " << without.cost
					<< " without, expected " << q.cost << flush;
		}
		cout << good << " of " << allQueries ().size () << endl;
		QUNIT_IS_EQUAL (good, (int) allQueries ().size ());
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 4:
	{
		// every example: the memoized plan is the non-memoized plan, op for op (names, output
		// schemas, tuple counts, predicates, inputs), so Stage 1's tie-breaking survives.  M1 is
		// a tie: n then r and r then n both cost 25 + 5 + 125 = 155, and the first split tried
		// (mask 1, n on the left) is kept, with or without memoization
		cout << "TEST 4...memoized plan identical to the non-memoized plan, every example..." << flush;
		int good = 0;
		for (auto &q : allQueries ()) {
			Optimized with (allTables, q.sql, true);
			Optimized without (allTables, q.sql, false);
			if (!with.ok () || !without.ok ()) {
				cout << "\n  " << q.name << " could not optimize" << flush;
				continue;
			}
			string why;
			if (samePlan (with.plan, without.plan, why))
				good++;
			else
				cout << "\n  " << q.name << ": " << why << flush;
		}
		cout << good << " of " << allQueries ().size () << endl;
		QUNIT_IS_EQUAL (good, (int) allQueries ().size ());

		Optimized m1With (allTables, query ("M1").sql, true);
		Optimized m1Without (allTables, query ("M1").sql, false);
		QUNIT_IS_TRUE (m1With.ok () && m1Without.ok ());
		if (m1With.ok () && m1Without.ok ()) {
			QUNIT_IS_TRUE (m1With.plan->isJoin () && m1Without.plan->isJoin ());
			if (m1With.plan->isJoin () && m1Without.plan->isJoin ()) {
				QUNIT_IS_EQUAL (m1With.plan->toJoin ()->getLeftInput ()->getOutputTable ()->getName (),
					string ("scan_1_n"));
				QUNIT_IS_EQUAL (m1Without.plan->toJoin ()->getLeftInput ()->getOutputTable ()->getName (),
					string ("scan_1_n"));
			}
		}
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 5:
	{
		// every example: the memoized plan passes the Stage 2 checker with the cost the optimizer
		// returned, and that cost is the sum of the tuple counts of the plan's ops
		cout << "TEST 5...memoized plans pass checkPlan, every example..." << flush;
		int good = 0;
		for (auto &q : allQueries ()) {
			Optimized with (allTables, q.sql, true);
			if (!with.ok ()) {
				cout << "\n  " << q.name << " could not optimize" << flush;
				continue;
			}
			bool sumOk = closeEnough (sumTupleCounts (with.plan), with.cost, 1e-6);
			bool checked = with.check (allTables);
			if (sumOk && checked)
				good++;
			else
				cout << "\n  " << q.name << (sumOk ? "" : ": cost is not the sum of the tuple counts")
					<< (checked ? "" : ": rejected by checkPlan") << flush;
		}
		cout << good << " of " << allQueries ().size () << endl;
		QUNIT_IS_EQUAL (good, (int) allQueries ().size ());
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 6:
	{
		// two queries over the same aliases (n, r) with different required output columns, one
		// after the other, both memoized.  Each top-level call has its own memo table, so the
		// second does all 3 subsets' work itself and its root outputs exactly n_n_regionkey; a
		// cache kept from the first query would answer {n, r} from memory (0 calls) with the
		// first query's root, whose schema is n_n_name, r_r_name
		cout << "TEST 6...same aliases, different output columns..." << flush;
		Optimized first (allTables, "select n.n_name, r.r_name from nation as n, region as r", true);
		Optimized second (allTables, "select n.n_regionkey from nation as n, region as r", true);
		QUNIT_IS_TRUE (first.ok () && second.ok ());
		if (first.ok () && second.ok ()) {
			cout << second.calls << " calls for the second query (expected 3)" << endl;
			QUNIT_IS_TRUE (attNames (first.plan->getOutputTable ()) ==
				vector <string> ({"n_n_name", "r_r_name"}));
			QUNIT_IS_TRUE (attNames (second.plan->getOutputTable ()) == vector <string> ({"n_n_regionkey"}));
			QUNIT_IS_EQUAL (first.calls, 3L);
			QUNIT_IS_EQUAL (second.calls, 3L);
			QUNIT_IS_TRUE (second.check (allTables));
		}
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 7:
	{
		// the same alias a for two different base tables, with a predicate only in the second
		// query.  The second plan must scan nation (not region), apply the predicate, and cost
		// what the same query costs without memoization
		cout << "TEST 7...same alias, different base table and predicate..." << flush;
		string secondSql = "select a.n_name from nation as a where a.n_name = \"FRANCE\"";
		Optimized first (allTables, "select a.r_name from region as a", true);
		Optimized second (allTables, secondSql, true);
		Optimized reference (allTables, secondSql, false);
		QUNIT_IS_TRUE (first.ok () && second.ok () && reference.ok ());
		if (first.ok () && second.ok () && reference.ok ()) {
			cout << "cost " << second.cost << ", expected " << reference.cost << endl;
			QUNIT_IS_TRUE (first.plan->isTableScan () && second.plan->isTableScan ());
			if (first.plan->isTableScan () && second.plan->isTableScan ()) {
				QUNIT_IS_EQUAL (first.plan->toTableScan ()->getInputTableName (), string ("region"));
				QUNIT_IS_EQUAL (second.plan->toTableScan ()->getInputTableName (), string ("nation"));
				QUNIT_IS_EQUAL (second.plan->toTableScan ()->getPredicates ().size (), (size_t) 1);
			}
			QUNIT_IS_TRUE (attNames (second.plan->getOutputTable ()) == vector <string> ({"a_n_name"}));
			QUNIT_IS_EQUAL (second.calls, 1L);
			QUNIT_IS_TRUE (closeEnough (second.cost, reference.cost, 1e-6));
			QUNIT_IS_TRUE (second.check (allTables));
		}
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 8:
	{
		// M8 (four aliases) twice in a row, memoized: each run does its own work, 2^4 - 1 = 15
		// calls, with nothing carried over from the first run.  Without memoization,
		// f(4) = 1 + 2 * (4 * 1 + 6 * 5 + 4 * 37) = 365.  All three costs are M8's cost in
		// Examples.sql
		cout << "TEST 8...the same query twice, no carry-over..." << flush;
		Optimized run1 (allTables, query ("M8").sql, true);
		Optimized run2 (allTables, query ("M8").sql, true);
		Optimized without (allTables, query ("M8").sql, false);
		QUNIT_IS_TRUE (run1.ok () && run2.ok () && without.ok ());
		if (run1.ok () && run2.ok () && without.ok ()) {
			cout << run1.calls << " and " << run2.calls << " calls with (expected 15 and 15), "
				<< without.calls << " without (expected 365)" << endl;
			QUNIT_IS_EQUAL (run1.calls, 15L);
			QUNIT_IS_EQUAL (run2.calls, 15L);
			QUNIT_IS_EQUAL (without.calls, 365L);
			QUNIT_IS_TRUE (closeEnough (run1.cost, query ("M8").cost, 1e-6));
			QUNIT_IS_TRUE (closeEnough (run2.cost, query ("M8").cost, 1e-6));
			QUNIT_IS_TRUE (closeEnough (without.cost, query ("M8").cost, 1e-6));
		}
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	default:
		break;
	}

	return qunit.errors ();
}
