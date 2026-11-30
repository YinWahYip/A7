/****************************************************
** COMP 530 A7 -- Stage 1 tests: the optimizer     **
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
**   studentUnitTestStage1          run all        **
**   studentUnitTestStage1 N        start from N   **
**   studentUnitTestStage1 N only   run N and stop **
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
		// an example of the format: a one-table query with a GROUP BY.  The expected cost is
		// the one in Examples.sql.  A correct plan is a single table scan, so we also look at
		// the shape of the plan and at the number of tuples it says it returns
		cout << "TEST 1...E2..." << flush;
		Optimized o (allTables, query ("E2").sql);
		QUNIT_IS_TRUE (o.ok ());
		if (o.ok ()) {
			cout << "cost " << o.cost << ", expected " << query ("E2").cost << endl;
			QUNIT_IS_TRUE (closeEnough (o.cost, query ("E2").cost, 1e-6));
			QUNIT_IS_TRUE (o.plan->isTableScan ());
			QUNIT_IS_TRUE (closeEnough (o.plan->getStats ()->getTupleCount (), o.cost, 1e-6));
			QUNIT_IS_TRUE (attNames (o.plan->getOutputTable ()) == vector <string> ({
				"l_l_quantity", "l_l_extendedprice", "l_l_discount", "l_l_tax", "l_l_returnflag"}));
		}
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 2:
	{
		// E1: one table, three equality selections.  Cost 1 (Examples.sql); a single scan
		// carrying all three predicates
		cout << "TEST 2...E1..." << flush;
		Optimized o (allTables, query ("E1").sql);
		QUNIT_IS_TRUE (o.ok ());
		if (o.ok ()) {
			cout << "cost " << o.cost << ", expected " << query ("E1").cost << endl;
			QUNIT_IS_TRUE (closeEnough (o.cost, query ("E1").cost, 1e-6));
			QUNIT_IS_TRUE (o.plan->isTableScan ());
			if (o.plan->isTableScan ())
				QUNIT_IS_EQUAL ((int) o.plan->toTableScan ()->getPredicates ().size (), 3);
		}
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 3:
	{
		// M6: one table, no WHERE.  Cost 5 = region's tuple count in myCat.  The scan applies
		// no predicates and outputs exactly r_r_name
		cout << "TEST 3...M6..." << flush;
		Optimized o (allTables, query ("M6").sql);
		QUNIT_IS_TRUE (o.ok ());
		if (o.ok ()) {
			cout << "cost " << o.cost << ", expected 5" << endl;
			QUNIT_IS_TRUE (closeEnough (o.cost, 5, 1e-6));
			QUNIT_IS_TRUE (closeEnough (o.cost, query ("M6").cost, 1e-6));
			QUNIT_IS_TRUE (o.plan->isTableScan ());
			if (o.plan->isTableScan ()) {
				QUNIT_IS_TRUE (o.plan->toTableScan ()->getPredicates ().empty ());
				QUNIT_IS_TRUE (attNames (o.plan->getOutputTable ()) == vector <string> ({"r_r_name"}));
			}
		}
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 4:
	{
		// M1: nation x region, no predicates.  By hand: scan n = 25, scan r = 5, and the cross
		// product 25 * 5 = 125, so 155.  The root is a join with no predicates
		cout << "TEST 4...M1..." << flush;
		Optimized o (allTables, query ("M1").sql);
		QUNIT_IS_TRUE (o.ok ());
		if (o.ok ()) {
			cout << "cost " << o.cost << ", expected 155" << endl;
			QUNIT_IS_TRUE (closeEnough (o.cost, 25 + 5 + 25 * 5, 1e-6));
			QUNIT_IS_TRUE (closeEnough (o.cost, query ("M1").cost, 1e-6));
			QUNIT_IS_TRUE (o.plan->isJoin ());
			if (o.plan->isJoin ())
				QUNIT_IS_TRUE (o.plan->toJoin ()->getPredicates ().empty ());
		}
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 5:
	{
		// M2: nation x region where r_name = "AMERICA".  By hand: region has 5 tuples and 5
		// distinct r_name, so its scan returns 5 / 5 = 1; nation 25; the cross product 25 * 1.
		// Total 1 + 25 + 25 = 51.  The predicate is at r's scan
		cout << "TEST 5...M2..." << flush;
		Optimized o (allTables, query ("M2").sql);
		QUNIT_IS_TRUE (o.ok ());
		if (o.ok ()) {
			cout << "cost " << o.cost << ", expected 51" << endl;
			QUNIT_IS_TRUE (closeEnough (o.cost, 1 + 25 + 25, 1e-6));
			QUNIT_IS_TRUE (closeEnough (o.cost, query ("M2").cost, 1e-6));
			LogicalTableScan *r = findScan (o.plan, "r", allTables);
			LogicalTableScan *n = findScan (o.plan, "n", allTables);
			QUNIT_IS_TRUE (r != nullptr && n != nullptr);
			if (r != nullptr && n != nullptr) {
				QUNIT_IS_EQUAL ((int) r->getPredicates ().size (), 1);
				QUNIT_IS_TRUE (n->getPredicates ().empty ());
			}
		}
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 6:
	{
		// E3 and J3: two tables; comma syntax and JOIN ... ON must give the same cost
		cout << "TEST 6...E3/J3..." << flush;
		Optimized oE3 (allTables, query ("E3").sql);
		QUNIT_IS_TRUE (oE3.ok ());
		if (oE3.ok ()) {
			cout << "E3 cost " << oE3.cost << ", expected " << query ("E3").cost << "..." << flush;
			QUNIT_IS_TRUE (closeEnough (oE3.cost, query ("E3").cost, 1e-6));
		}
		Optimized oJ3 (allTables, query ("J3").sql);
		QUNIT_IS_TRUE (oJ3.ok ());
		if (oJ3.ok ()) {
			cout << "J3 cost " << oJ3.cost << ", expected " << query ("J3").cost << "..." << flush;
			QUNIT_IS_TRUE (closeEnough (oJ3.cost, query ("J3").cost, 1e-6));
		}
		if (oE3.ok () && oJ3.ok ())
			QUNIT_IS_TRUE (closeEnough (oE3.cost, oJ3.cost, 1e-6));
		cout << endl;
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 7:
	{
		// E4 and J4: three tables
		cout << "TEST 7...E4/J4..." << flush;
		Optimized oE4 (allTables, query ("E4").sql);
		QUNIT_IS_TRUE (oE4.ok ());
		if (oE4.ok ()) {
			cout << "E4 cost " << oE4.cost << ", expected " << query ("E4").cost << "..." << flush;
			QUNIT_IS_TRUE (closeEnough (oE4.cost, query ("E4").cost, 1e-6));
		}
		Optimized oJ4 (allTables, query ("J4").sql);
		QUNIT_IS_TRUE (oJ4.ok ());
		if (oJ4.ok ()) {
			cout << "J4 cost " << oJ4.cost << ", expected " << query ("J4").cost << "..." << flush;
			QUNIT_IS_TRUE (closeEnough (oJ4.cost, query ("J4").cost, 1e-6));
		}
		if (oE4.ok () && oJ4.ok ())
			QUNIT_IS_TRUE (closeEnough (oE4.cost, oJ4.cost, 1e-6));
		cout << endl;
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 8:
	{
		// E5 and J5: five tables
		cout << "TEST 8...E5/J5..." << flush;
		Optimized oE5 (allTables, query ("E5").sql);
		QUNIT_IS_TRUE (oE5.ok ());
		if (oE5.ok ()) {
			cout << "E5 cost " << oE5.cost << ", expected " << query ("E5").cost << "..." << flush;
			QUNIT_IS_TRUE (closeEnough (oE5.cost, query ("E5").cost, 1e-6));
		}
		Optimized oJ5 (allTables, query ("J5").sql);
		QUNIT_IS_TRUE (oJ5.ok ());
		if (oJ5.ok ()) {
			cout << "J5 cost " << oJ5.cost << ", expected " << query ("J5").cost << "..." << flush;
			QUNIT_IS_TRUE (closeEnough (oJ5.cost, query ("J5").cost, 1e-6));
		}
		if (oE5.ok () && oJ5.ok ())
			QUNIT_IS_TRUE (closeEnough (oE5.cost, oJ5.cost, 1e-6));
		cout << endl;
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 9:
	{
		// E6 and J6: six tables
		cout << "TEST 9...E6/J6..." << flush;
		Optimized oE6 (allTables, query ("E6").sql);
		QUNIT_IS_TRUE (oE6.ok ());
		if (oE6.ok ()) {
			cout << "E6 cost " << oE6.cost << ", expected " << query ("E6").cost << "..." << flush;
			QUNIT_IS_TRUE (closeEnough (oE6.cost, query ("E6").cost, 1e-6));
		}
		Optimized oJ6 (allTables, query ("J6").sql);
		QUNIT_IS_TRUE (oJ6.ok ());
		if (oJ6.ok ()) {
			cout << "J6 cost " << oJ6.cost << ", expected " << query ("J6").cost << "..." << flush;
			QUNIT_IS_TRUE (closeEnough (oJ6.cost, query ("J6").cost, 1e-6));
		}
		if (oE6.ok () && oJ6.ok ())
			QUNIT_IS_TRUE (closeEnough (oE6.cost, oJ6.cost, 1e-6));
		cout << endl;
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 10:
	{
		// E7 and J7: self-joins; o1/o2, l1/l2, c1/c2 are scanned as separate aliases
		cout << "TEST 10...E7/J7..." << flush;
		Optimized oE7 (allTables, query ("E7").sql);
		QUNIT_IS_TRUE (oE7.ok ());
		if (oE7.ok ()) {
			cout << "E7 cost " << oE7.cost << ", expected " << query ("E7").cost << "..." << flush;
			QUNIT_IS_TRUE (closeEnough (oE7.cost, query ("E7").cost, 1e-6));
		}
		Optimized oJ7 (allTables, query ("J7").sql);
		QUNIT_IS_TRUE (oJ7.ok ());
		if (oJ7.ok ()) {
			cout << "J7 cost " << oJ7.cost << ", expected " << query ("J7").cost << "..." << flush;
			QUNIT_IS_TRUE (closeEnough (oJ7.cost, query ("J7").cost, 1e-6));
		}
		if (oE7.ok () && oJ7.ok ())
			QUNIT_IS_TRUE (closeEnough (oE7.cost, oJ7.cost, 1e-6));
		for (Optimized *x : {&oE7, &oJ7}) {
			if (!x->ok ())
				continue;
			multiset <string> got;
			for (auto s : allScans (x->plan))
				got.insert (scanAlias (s, allTables));
			QUNIT_IS_TRUE (got == multiset <string> ({"c1", "c2", "l1", "l2", "o1", "o2", "p"}));
		}
		cout << endl;
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 11:
	{
		// M3: (n.n_name = "FRANCE" or r.r_name = "AMERICA") refers to both tables, so it must
		// be applied at the join, after the join predicate (getAllPredicates order), and not at
		// either scan.  Cost 35 (Examples.sql)
		cout << "TEST 11...M3..." << flush;
		Optimized o (allTables, query ("M3").sql);
		QUNIT_IS_TRUE (o.ok ());
		if (o.ok ()) {
			cout << "cost " << o.cost << ", expected " << query ("M3").cost << endl;
			QUNIT_IS_TRUE (closeEnough (o.cost, query ("M3").cost, 1e-6));
			QUNIT_IS_TRUE (o.plan->isJoin ());
			vector <ExprTreePtr> all = o.stmt->getQuery ().getAllPredicates ();
			if (o.plan->isJoin ())
				QUNIT_IS_TRUE (predStrings (o.plan->toJoin ()->getPredicates ()) == predStrings (all));
			for (auto s : allScans (o.plan))
				QUNIT_IS_TRUE (s->getPredicates ().empty ());
		}
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 12:
	{
		// M4: n_name is used only in WHERE, so n's scan still applies that predicate but
		// outputs only the join key n_n_nationkey.  Cost 10401 (Examples.sql)
		cout << "TEST 12...M4..." << flush;
		Optimized o (allTables, query ("M4").sql);
		QUNIT_IS_TRUE (o.ok ());
		if (o.ok ()) {
			cout << "cost " << o.cost << ", expected " << query ("M4").cost << endl;
			QUNIT_IS_TRUE (closeEnough (o.cost, query ("M4").cost, 1e-6));
			LogicalTableScan *n = findScan (o.plan, "n", allTables);
			QUNIT_IS_TRUE (n != nullptr);
			if (n != nullptr) {
				QUNIT_IS_TRUE (attNames (n->getOutputTable ()) == vector <string> ({"n_n_nationkey"}));
				QUNIT_IS_EQUAL ((int) n->getPredicates ().size (), 1);
			}
		}
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 13:
	{
		// M5: customer joined with itself.  Cost 155929.529406 (Examples.sql).  By the naming
		// rule, the scans are scan_2_c1 and scan_2_c2 and the root is join_2_c1_2_c2
		cout << "TEST 13...M5..." << flush;
		Optimized o (allTables, query ("M5").sql);
		QUNIT_IS_TRUE (o.ok ());
		if (o.ok ()) {
			cout << "cost " << o.cost << ", expected " << query ("M5").cost << endl;
			QUNIT_IS_TRUE (closeEnough (o.cost, query ("M5").cost, 1e-6));
			QUNIT_IS_EQUAL (o.plan->getOutputTable ()->getName (), string ("join_2_c1_2_c2"));
			LogicalTableScan *c1 = findScan (o.plan, "c1", allTables);
			LogicalTableScan *c2 = findScan (o.plan, "c2", allTables);
			QUNIT_IS_TRUE (c1 != nullptr && c2 != nullptr);
			if (c1 != nullptr && c2 != nullptr) {
				QUNIT_IS_EQUAL (c1->getOutputTable ()->getName (), string ("scan_2_c1"));
				QUNIT_IS_EQUAL (c2->getOutputTable ()->getName (), string ("scan_2_c2"));
			}
		}
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 14:
	{
		// M7: NOT and arithmetic predicates on one table
		cout << "TEST 14...M7..." << flush;
		Optimized oM7 (allTables, query ("M7").sql);
		QUNIT_IS_TRUE (oM7.ok ());
		if (oM7.ok ()) {
			cout << "M7 cost " << oM7.cost << ", expected " << query ("M7").cost << "..." << flush;
			QUNIT_IS_TRUE (closeEnough (oM7.cost, query ("M7").cost, 1e-6));
		}
		cout << endl;
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 15:
	{
		// M8 and M9: the same four-table query in both syntaxes
		cout << "TEST 15...M8/M9..." << flush;
		Optimized oM8 (allTables, query ("M8").sql);
		QUNIT_IS_TRUE (oM8.ok ());
		if (oM8.ok ()) {
			cout << "M8 cost " << oM8.cost << ", expected " << query ("M8").cost << "..." << flush;
			QUNIT_IS_TRUE (closeEnough (oM8.cost, query ("M8").cost, 1e-6));
		}
		Optimized oM9 (allTables, query ("M9").sql);
		QUNIT_IS_TRUE (oM9.ok ());
		if (oM9.ok ()) {
			cout << "M9 cost " << oM9.cost << ", expected " << query ("M9").cost << "..." << flush;
			QUNIT_IS_TRUE (closeEnough (oM9.cost, query ("M9").cost, 1e-6));
		}
		if (oM8.ok () && oM9.ok ())
			QUNIT_IS_TRUE (closeEnough (oM8.cost, oM9.cost, 1e-6));
		cout << endl;
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 16:
	{
		// numCalls, memoization off, counter reset before each query.  From the recursion as
		// specified: f(1) = 1, and f(n) = 1 + the sum over the 2^n - 2 splits of
		// f(|T'|) + f(n - |T'|).  So f(2) = 1 + 2 * (1 + 1) = 5, and
		// f(3) = 1 + 3 * (f(1) + f(2)) + 3 * (f(2) + f(1)) = 1 + 18 + 18 = 37
		cout << "TEST 16...numCalls for M1 and E4..." << flush;
		SFWQuery :: resetNumCalls ();
		Optimized two (allTables, query ("M1").sql, false);
		SFWQuery :: resetNumCalls ();
		Optimized three (allTables, query ("E4").sql, false);
		QUNIT_IS_TRUE (two.ok () && three.ok ());
		cout << two.calls << " calls for M1 (expected 5), " << three.calls << " for E4 (expected 37)" << endl;
		QUNIT_IS_EQUAL (two.calls, 5L);
		QUNIT_IS_EQUAL (three.calls, 37L);
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 17:
	{
		// E3 structure: the root outputs exactly l_l_shipmode (SELECT and GROUP BY), and by the
		// naming rule it is join_1_l_1_o, stored at join_1_l_1_o.bin; every op's storage
		// location is its name followed by .bin
		cout << "TEST 17...E3 root schema and names..." << flush;
		Optimized o (allTables, query ("E3").sql);
		QUNIT_IS_TRUE (o.ok ());
		if (o.ok ()) {
			cout << "root " << o.plan->getOutputTable ()->getName () << endl;
			QUNIT_IS_TRUE (attNames (o.plan->getOutputTable ()) == vector <string> ({"l_l_shipmode"}));
			QUNIT_IS_EQUAL (o.plan->getOutputTable ()->getName (), string ("join_1_l_1_o"));
			QUNIT_IS_EQUAL (o.plan->getOutputTable ()->getStorageLoc (), string ("join_1_l_1_o.bin"));
			vector <LogicalOpPtr> ops;
			collectOps (o.plan, ops);
			for (auto &op : ops)
				QUNIT_IS_EQUAL (op->getOutputTable ()->getStorageLoc (), op->getOutputTable ()->getName () + ".bin");
		}
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 18:
	{
		// every example: the returned cost is the sum of the tuple counts of every op in the
		// plan, and every alias in the FROM clause is scanned exactly once
		cout << "TEST 18...cost sum and one scan per alias, every example..." << flush;
		int good = 0;
		for (auto &q : allQueries ()) {
			Optimized o (allTables, q.sql);
			if (!o.ok ()) {
				cout << "\n  " << q.name << " could not optimize" << flush;
				continue;
			}
			multiset <string> want, got;
			for (auto &t : o.stmt->getQuery ().getTables ())
				want.insert (t.second);
			for (auto s : allScans (o.plan))
				got.insert (scanAlias (s, allTables));
			bool ok = closeEnough (sumTupleCounts (o.plan), o.cost, 1e-6) && want == got;
			if (ok)
				good++;
			else
				cout << "\n  " << q.name << " wrong" << flush;
		}
		cout << good << " of " << allQueries ().size () << endl;
		QUNIT_IS_EQUAL (good, (int) allQueries ().size ());
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 19:
	{
		// E3 predicate placement.  getAllPredicates () is: [0] the join predicate, [1] the o
		// predicate, [2..6] the five l predicates.  o's scan has exactly [1]; l's scan exactly
		// [2..6], in that order; the join exactly [0]
		cout << "TEST 19...E3 predicate placement..." << flush;
		Optimized o (allTables, query ("E3").sql);
		QUNIT_IS_TRUE (o.ok ());
		if (o.ok ()) {
			vector <string> all;
			vector <ExprTreePtr> preds = o.stmt->getQuery ().getAllPredicates ();
			all = predStrings (preds);
			QUNIT_IS_EQUAL ((int) all.size (), 7);
			LogicalTableScan *os = findScan (o.plan, "o", allTables);
			LogicalTableScan *ls = findScan (o.plan, "l", allTables);
			QUNIT_IS_TRUE (os != nullptr && ls != nullptr && o.plan->isJoin ());
			if (os != nullptr && ls != nullptr && o.plan->isJoin () && all.size () == 7) {
				QUNIT_IS_TRUE (predStrings (os->getPredicates ()) == vector <string> ({all[1]}));
				QUNIT_IS_TRUE (predStrings (ls->getPredicates ()) == vector <string> (all.begin () + 2, all.end ()));
				QUNIT_IS_TRUE (predStrings (o.plan->toJoin ()->getPredicates ()) == vector <string> ({all[0]}));
			}
			cout << "done" << endl;
		}
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 20:
	{
		// a predicate referring to no table.  MyDB_Stats leaves the tuple count unchanged for
		// an equality with no identifier, so the cost is M1's, 155.  By the rule, it goes to
		// the side holding the smallest alias, so it is applied exactly once, at n's scan
		cout << "TEST 20...(1 = 1)..." << flush;
		Optimized o (allTables, "select n.n_name, r.r_name from nation as n, region as r where (1 = 1)");
		QUNIT_IS_TRUE (o.ok ());
		if (!o.ok ())
			cout << "could not optimize: " << o.error << endl;
		else {
			cout << "cost " << o.cost << ", expected " << query ("M1").cost << endl;
			QUNIT_IS_TRUE (closeEnough (o.cost, query ("M1").cost, 1e-6));
			LogicalTableScan *n = findScan (o.plan, "n", allTables);
			LogicalTableScan *r = findScan (o.plan, "r", allTables);
			QUNIT_IS_TRUE (n != nullptr && r != nullptr && o.plan->isJoin ());
			if (n != nullptr && r != nullptr && o.plan->isJoin ()) {
				QUNIT_IS_EQUAL ((int) n->getPredicates ().size (), 1);
				QUNIT_IS_TRUE (r->getPredicates ().empty ());
				QUNIT_IS_TRUE (o.plan->toJoin ()->getPredicates ().empty ());
			}
		}
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 21:
	{
		// r.r_name and r_r.name both format as r_r_name, even though the query selects only r.r_regionkey.
		cout << "TEST 21...collision in unselected attributes..." << endl;
		auto tables = allTables;
		auto schema = make_shared <MyDB_Schema> ();
		schema->appendAtt ({"name", make_shared <MyDB_StringAttType> ()});
		auto labels = make_shared <MyDB_Table> ("labels", "labels.bin", schema);
		vector <size_t> distinct {2};
		labels->setTupleCount (2);
		labels->setDistinctValues (distinct);
		tables.emplace ("labels", labels);

		string diagnostic;
		auto collision = [&] {
			CerrCapture capture;
			Optimized o (tables, "select r.r_regionkey from region as r, labels as r_r", false);
			diagnostic = capture.buf.str ();
			return o;
		} ();
		QUNIT_IS_TRUE (collision.error.empty ());
		QUNIT_IS_TRUE (collision.plan == nullptr);
		QUNIT_IS_EQUAL (collision.cost, -1);
		QUNIT_IS_EQUAL (collision.calls, 0L);
		QUNIT_IS_TRUE (diagnostic.find ("r_r_name") != string::npos);

		// A different alias makes the same query a cross product of 5 and 2 rows.
		Optimized valid (tables, "select r.r_regionkey from region as r, labels as rr", false);
		QUNIT_IS_TRUE (valid.ok ());
		QUNIT_IS_EQUAL (valid.cost, 5 + 2 + 5 * 2);
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 22:
	{
		// Rename M9's aliases so the two child joins would both be p_q_s if joined with underscores alone.
		cout << "TEST 22...output names for underscore aliases..." << endl;
		Optimized o (allTables,
			"select p.p_name, s.n_name from (part as p join partsupp as q_s"
			" on p.p_partkey = q_s.ps_partkey and p.p_size = 15)"
			" join (supplier as p_q join nation as s on p_q.s_nationkey = s.n_nationkey"
			" and s.n_name = \"FRANCE\") on q_s.ps_suppkey = p_q.s_suppkey", false);
		QUNIT_IS_TRUE (o.ok ());
		if (o.ok ()) {
			QUNIT_IS_TRUE (closeEnough (o.cost, query ("M9").cost, 1e-6));
			vector <LogicalOpPtr> ops;
			collectOps (o.plan, ops);
			set <string> names;
			for (auto &op : ops) {
				auto output = op->getOutputTable ();
				names.insert (output->getName ());
				QUNIT_IS_EQUAL (output->getStorageLoc (), output->getName () + ".bin");
			}
			QUNIT_IS_EQUAL (names.size (), ops.size ());
			QUNIT_IS_TRUE (names == set <string> ({"scan_1_p", "scan_3_q_s", "scan_3_p_q", "scan_1_s",
				"join_1_p_3_q_s", "join_3_p_q_1_s", "join_1_p_3_p_q_3_q_s_1_s"}));
		}
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 23:
	{
		// M6's region scan starts with 5 rows and 5 distinct values per column. Costing applies
		// the last predicate first. Range then equality gives (5/3)/(5/3) = 1. In reverse it
		// gives (5/5)/3 = 1/3. The distinct count for r_name is capped at the resulting row count.
		cout << "TEST 23...scan predicate order and distinct counts..." << endl;
		string base = query ("M6").sql + " where ";
		string eq = "(r.r_regionkey = 2)", range = "(r.r_name < \"M\")";
		Optimized rangeFirst (allTables, base + eq + " and " + range, false);
		Optimized equalityFirst (allTables, base + range + " and " + eq, false);
		QUNIT_IS_TRUE (rangeFirst.ok () && rangeFirst.plan->isTableScan ());
		QUNIT_IS_TRUE (equalityFirst.ok () && equalityFirst.plan->isTableScan ());
		QUNIT_IS_TRUE (closeEnough (rangeFirst.cost, 1));
		QUNIT_IS_TRUE (closeEnough (equalityFirst.cost, 1.0 / 3));
		for (Optimized *o : {&rangeFirst, &equalityFirst}) {
			if (o->ok () && o->plan->isTableScan ()) {
				auto predicates = o->stmt->getQuery ().getAllPredicates ();
				QUNIT_IS_TRUE (predStrings (o->plan->toTableScan ()->getPredicates ()) == predStrings (predicates));
				QUNIT_IS_TRUE (closeEnough (o->plan->getStats ()->getAttVals ("r_r_name"), o->cost));
			}
		}
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 24:
	{
		// Use M4's inputs with two join equalities. Starting with the nation key gives
		// 10000*25/25 rows, then divides by 5. Starting with the supplier key gives
		// 10000*25/10000 rows, then divides by 25. Both plans pay for the same two scans.
		cout << "TEST 24...ON and WHERE order in join costing..." << endl;
		string base = "select s.s_name from supplier as s join nation as n on ";
		string nationKey = "(s.s_nationkey = n.n_nationkey)", supplierKey = "(n.n_regionkey = s.s_suppkey)";
		Optimized nationFirst (allTables, base + nationKey + " where " + supplierKey, false);
		Optimized supplierFirst (allTables, base + supplierKey + " where " + nationKey, false);
		QUNIT_IS_TRUE (nationFirst.ok () && nationFirst.plan->isJoin ());
		QUNIT_IS_TRUE (supplierFirst.ok () && supplierFirst.plan->isJoin ());
		QUNIT_IS_EQUAL (nationFirst.cost, 10000 + 25 + 2000);
		QUNIT_IS_EQUAL (supplierFirst.cost, 10000 + 25 + 1);
		for (Optimized *o : {&nationFirst, &supplierFirst}) {
			if (o->ok () && o->plan->isJoin ()) {
				auto predicates = o->stmt->getQuery ().getAllPredicates ();
				QUNIT_IS_TRUE (predStrings (o->plan->toJoin ()->getPredicates ()) == predStrings (predicates));
				QUNIT_IS_EQUAL (o->plan->getStats ()->getAttVals ("s_s_name"), o->cost - 10000 - 25);
			}
		}
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 25:
	{
		// Give M5's self-join shape two identical 5-row scans of region with no scan predicates.
		// Both splits cost 5 + 5 + 5. Sorted alias enumeration tries r1 on the left first.
		cout << "TEST 25...equal-cost join splits..." << endl;
		Optimized o (allTables, "select r2.r_name, r1.r_name from region as r2, region as r1"
			" where (r2.r_regionkey = r1.r_regionkey)", false);
		QUNIT_IS_TRUE (o.ok () && o.plan->isJoin ());
		QUNIT_IS_EQUAL (o.cost, 5 + 5 + 5);
		QUNIT_IS_EQUAL (o.calls, 5L);
		auto scans = allScans (o.plan);
		QUNIT_IS_EQUAL (scans.size (), 2);
		if (scans.size () == 2) {
			QUNIT_IS_EQUAL (scanAlias (scans[0], allTables), "r1");
			QUNIT_IS_EQUAL (scanAlias (scans[1], allTables), "r2");
			QUNIT_IS_EQUAL (scans[0]->getStats ()->getTupleCount (), 5);
			QUNIT_IS_EQUAL (scans[1]->getStats ()->getTupleCount (), 5);
		}
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 26:
	{
		// M2's filter still runs when the root only needs n_name for grouping and no region columns.
		cout << "TEST 26...grouping-only and empty scan projections..." << endl;
		Optimized o (allTables, "select sum (1) from nation as n, region as r"
			" where r.r_name = \"AMERICA\" group by n.n_name", false);
		QUNIT_IS_TRUE (o.ok ());
		if (o.ok ()) {
			QUNIT_IS_TRUE (closeEnough (o.cost, query ("M2").cost, 1e-6));
			QUNIT_IS_TRUE (attNames (o.plan->getOutputTable ()) == vector <string> ({"n_n_name"}));
			LogicalTableScan *r = findScan (o.plan, "r", allTables);
			QUNIT_IS_TRUE (r != nullptr);
			if (r != nullptr) {
				QUNIT_IS_TRUE (attNames (r->getOutputTable ()).empty ());
				QUNIT_IS_EQUAL (r->getStats ()->getTupleCount (), 1);
			}
		}
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	default:
		break;
	}

	return qunit.errors ();
}
