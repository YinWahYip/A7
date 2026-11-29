/****************************************************
** COMP 530 A7 -- Stage 2 tests: checkPlan         **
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
**   studentUnitTestStage2          run all        **
**   studentUnitTestStage2 N        start from N   **
**   studentUnitTestStage2 N only   run N and stop **
****************************************************/

#include "QUnit.h"
#include "Queries.h"
#include "TestHelpers.h"
#include <iostream>
#include <map>
#include <set>

#define FALLTHROUGH_INTENDED do {} while (0)

static bool runOne = false;

// a query, its predicates (in getAllPredicates () order), and a PlanBuilder for its tables
struct Fixture {
	Optimized o;
	vector <ExprTreePtr> P;
	shared_ptr <PlanBuilder> b;

	Fixture (map <string, MyDB_TablePtr> &allTables, string name) : o (allTables, query (name).sql) {
		if (o.stmt != nullptr && o.stmt->isSFWQuery ()) {
			P = o.stmt->getQuery ().getAllPredicates ();
			b = make_shared <PlanBuilder> (allTables, o.stmt->getQuery ().getTables ());
		}
	}

	bool ok () {return o.ok () && b != nullptr;}

	// the query's predicates at the given positions, in the order given
	vector <ExprTreePtr> preds (vector <int> which) {
		vector <ExprTreePtr> res;
		for (int i : which)
			res.push_back (P.at (i));
		return res;
	}

	bool check (LogicalOpPtr plan, double cost, map <string, MyDB_TablePtr> &allTables) {
		return o.check (plan, cost, allTables);
	}

	// checkPlan with the plan's own (consistent) cost: the sum of its ops' tuple counts
	bool checkConsistent (LogicalOpPtr plan, map <string, MyDB_TablePtr> &allTables) {
		return o.check (plan, sumTupleCounts (plan), allTables);
	}
};

// M1 (nation as n, region as r, no predicates): scan n, scan r, cross product.  Cost by hand
// from the catalog: 25 + 5 + 25 * 5 = 155
static LogicalOpPtr m1Plan (Fixture &f, bool swapped = false,
	vector <string> rootAtts = {"n_n_name", "r_r_name"}) {
	LogicalOpPtr n = f.b->scan ("n", {"n_n_name"}, {});
	LogicalOpPtr r = f.b->scan ("r", {"r_r_name"}, {});
	return swapped ? f.b->join (r, n, rootAtts, {}) : f.b->join (n, r, rootAtts, {});
}

// M4 (supplier as s, nation as n; P[0] is the equijoin, P[1] is n_name = "FRANCE")
static LogicalOpPtr m4Plan (Fixture &f, vector <int> nPreds = {1},
	vector <string> nAtts = {"n_n_nationkey"},
	vector <string> sAtts = {"s_s_name", "s_s_nationkey"},
	vector <int> joinPreds = {0}) {
	LogicalOpPtr s = f.b->scan ("s", sAtts, {});
	LogicalOpPtr n = f.b->scan ("n", nAtts, f.preds (nPreds));
	return f.b->join (s, n, {"s_s_name"}, f.preds (joinPreds));
}

// E3 (orders as o, lineitem as l).  P[0] is the equijoin, P[1] is on o, P[2..6] are on l.
// The defaults give the correct plan: l's predicates at l's scan, o's at o's scan
static LogicalOpPtr e3Plan (Fixture &f,
	vector <int> lPreds = {2, 3, 4, 5, 6}, vector <string> lAtts = {"l_l_orderkey", "l_l_shipmode"},
	vector <int> oPreds = {1}, vector <string> oAtts = {"o_o_orderkey"},
	vector <int> joinPreds = {0}, vector <string> rootAtts = {"l_l_shipmode"}) {
	LogicalOpPtr l = f.b->scan ("l", lAtts, f.preds (lPreds));
	LogicalOpPtr o = f.b->scan ("o", oAtts, f.preds (oPreds));
	return f.b->join (l, o, rootAtts, f.preds (joinPreds));
}

static const char *verdict (bool accepted) {
	return accepted ? "accepted" : "rejected";
}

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
		// an example of the format: the plan the optimizer produces for E3 must be accepted,
		// and the same plan with a claimed cost that is off by one must be rejected
		cout << "TEST 1...E3 accepted, E3 with the wrong cost rejected..." << flush;
		Optimized o (allTables, query ("E3").sql);
		QUNIT_IS_TRUE (o.ok ());
		if (o.ok ()) {
			bool good = o.check (allTables);
			bool bad = o.check (o.plan, o.cost + 1, allTables);
			cout << (good ? "accepted" : "REJECTED") << ", wrong cost " << (bad ? "ACCEPTED" : "rejected") << endl;
			QUNIT_IS_TRUE (good);
			QUNIT_IS_TRUE (!bad);
		}
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 2:
	{
		// every example's optimizer plan is accepted, the JOIN ... ON forms included
		cout << "TEST 2...checkPlan accepts every example's plan..." << flush;
		int accepted = 0;
		for (auto &q : allQueries ()) {
			Optimized o (allTables, q.sql);
			if (o.ok () && o.check (allTables))
				accepted++;
			else
				cout << "\n  " << q.name << " not accepted" << flush;
		}
		cout << accepted << " of 21 accepted" << endl;
		QUNIT_IS_EQUAL (accepted, 21);
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 3:
	{
		// predicates are compared by string, not pointer: E3's plan is accepted by a second,
		// separate parse of E3, and by J3 (the same query written with JOIN ... ON)
		cout << "TEST 3...predicates compared by string..." << flush;
		Optimized e3a (allTables, query ("E3").sql);
		Optimized e3b (allTables, query ("E3").sql);
		Optimized j3 (allTables, query ("J3").sql);
		QUNIT_IS_TRUE (e3a.ok () && e3b.ok () && j3.ok ());
		if (e3a.ok () && e3b.ok () && j3.ok ()) {
			bool byOtherParse = e3b.check (e3a.plan, e3a.cost, allTables);
			bool byJ3 = j3.check (e3a.plan, e3a.cost, allTables);
			cout << "other parse " << verdict (byOtherParse) << ", J3 " << verdict (byJ3) << endl;
			QUNIT_IS_TRUE (byOtherParse);
			QUNIT_IS_TRUE (byJ3);
		}
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 4:
	{
		// correct but not optimal: E3 with (l.l_commitdate < l.l_receiptdate) applied at the join
		// instead of at l's scan (so l's scan must also output the two dates) is accepted with its
		// own cost, and rejected with that cost + 1
		cout << "TEST 4...selection at a join instead of a scan..." << flush;
		Fixture f (allTables, "E3");
		QUNIT_IS_TRUE (f.ok ());
		if (f.ok ()) {
			LogicalOpPtr plan = e3Plan (f, {2, 4, 5, 6},
				{"l_l_orderkey", "l_l_shipmode", "l_l_commitdate", "l_l_receiptdate"},
				{1}, {"o_o_orderkey"}, {0, 3});
			double cost = sumTupleCounts (plan);
			bool good = f.check (plan, cost, allTables);
			bool bad = f.check (plan, cost + 1, allTables);
			cout << verdict (good) << ", with cost + 1 " << verdict (bad) << endl;
			QUNIT_IS_TRUE (good);
			QUNIT_IS_TRUE (!bad);
		}
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 5:
	{
		// correct but not optimal join orders: E4 as (p x s) join ps, both equijoins at the top,
		// is accepted; M1 with its inputs swapped (r left, n right) is accepted at cost 155
		cout << "TEST 5...non-optimal join orders..." << flush;
		Fixture e4 (allTables, "E4");
		Fixture m1 (allTables, "M1");
		QUNIT_IS_TRUE (e4.ok () && m1.ok ());
		if (e4.ok () && m1.ok ()) {
			LogicalOpPtr p = e4.b->scan ("p", {"p_p_partkey"}, {});
			LogicalOpPtr s = e4.b->scan ("s", {"s_s_suppkey"}, {});
			LogicalOpPtr ps = e4.b->scan ("ps", {"ps_ps_partkey", "ps_ps_suppkey", "ps_ps_supplycost"}, {});
			LogicalOpPtr ptimess = e4.b->join (p, s, {"p_p_partkey", "s_s_suppkey"}, {});
			LogicalOpPtr plan = e4.b->join (ptimess, ps, {"ps_ps_partkey", "ps_ps_supplycost"}, e4.preds ({0, 1}));
			bool e4ok = e4.checkConsistent (plan, allTables);
			LogicalOpPtr swapped = m1Plan (m1, true);
			bool m1ok = m1.check (swapped, 155, allTables);
			cout << "E4 " << verdict (e4ok) << ", M1 swapped " << verdict (m1ok) << endl;
			QUNIT_IS_TRUE (e4ok);
			QUNIT_IS_TRUE (closeEnough (sumTupleCounts (swapped), 155));
			QUNIT_IS_TRUE (m1ok);
		}
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 6:
	{
		// the claimed cost, with absolute tolerance 0.0001: M1's hand-built plan, cost 155 by hand
		// (25 + 5 + 25 * 5).  155 and 155.00005 are accepted; 155.001 and 154.999 are rejected
		cout << "TEST 6...cost tolerance..." << flush;
		Fixture f (allTables, "M1");
		QUNIT_IS_TRUE (f.ok ());
		if (f.ok ()) {
			LogicalOpPtr plan = m1Plan (f);
			QUNIT_IS_TRUE (closeEnough (sumTupleCounts (plan), 155));
			bool exact = f.check (plan, 155, allTables);
			bool within = f.check (plan, 155.00005, allTables);
			bool above = f.check (plan, 155.001, allTables);
			bool below = f.check (plan, 154.999, allTables);
			cout << "155 " << verdict (exact) << ", 155.00005 " << verdict (within) << ", 155.001 "
				<< verdict (above) << ", 154.999 " << verdict (below) << endl;
			QUNIT_IS_TRUE (exact);
			QUNIT_IS_TRUE (within);
			QUNIT_IS_TRUE (!above);
			QUNIT_IS_TRUE (!below);
		}
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 7:
	{
		// a FROM table is never scanned: M1 as only n's scan, and E4 as only p join ps
		cout << "TEST 7...missing scan..." << flush;
		Fixture m1 (allTables, "M1");
		Fixture e4 (allTables, "E4");
		QUNIT_IS_TRUE (m1.ok () && e4.ok ());
		if (m1.ok () && e4.ok ()) {
			LogicalOpPtr onlyN = m1.b->scan ("n", {"n_n_name"}, {});
			bool m1got = m1.checkConsistent (onlyN, allTables);
			LogicalOpPtr p = e4.b->scan ("p", {"p_p_partkey"}, {});
			LogicalOpPtr ps = e4.b->scan ("ps", {"ps_ps_partkey", "ps_ps_supplycost"}, {});
			LogicalOpPtr noS = e4.b->join (p, ps, {"ps_ps_partkey", "ps_ps_supplycost"}, e4.preds ({0}));
			bool e4got = e4.checkConsistent (noS, allTables);
			cout << "M1 without r " << verdict (m1got) << ", E4 without s " << verdict (e4got) << endl;
			QUNIT_IS_TRUE (!m1got);
			QUNIT_IS_TRUE (!e4got);
		}
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 8:
	{
		// an un-aliased scan: M6 (region as r) scanning the base region table itself.  Rejected,
		// with at least two messages: the unmatched scan, and alias r never scanned
		cout << "TEST 8...un-aliased scan..." << flush;
		Fixture f (allTables, "M6");
		QUNIT_IS_TRUE (f.ok ());
		if (f.ok ()) {
			MyDB_TablePtr region = allTables["region"];
			LogicalOpPtr plan = f.b->scanOf (region, region, "scan_1_r", {"r_name"}, {});
			bool got;
			int messages;
			{
				CerrCapture capture;
				got = f.checkConsistent (plan, allTables);
				messages = capture.lines ();
			}
			cout << verdict (got) << ", " << messages << " messages" << endl;
			QUNIT_IS_TRUE (!got);
			QUNIT_IS_TRUE (messages >= 2);
		}
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 9:
	{
		// an alias scanned twice: M5 (customer as c1, customer as c2) with both scans reading c2's
		// copy (c1 never, c2 twice), and M1 with n scanned twice and r never
		cout << "TEST 9...alias repeated or swapped..." << flush;
		Fixture m5 (allTables, "M5");
		Fixture m1 (allTables, "M1");
		QUNIT_IS_TRUE (m5.ok () && m1.ok ());
		if (m5.ok () && m1.ok ()) {
			MyDB_TablePtr c2 = m5.b->aliased["c2"];
			LogicalOpPtr first = m5.b->scanOf (c2, c2, "scan_2_c1", {"c2_c_name", "c2_c_nationkey"}, {});
			LogicalOpPtr second = m5.b->scan ("c2", {"c2_c_name", "c2_c_nationkey"}, {});
			LogicalOpPtr m5plan = m5.b->join (first, second, {"c2_c_name"}, m5.preds ({0, 1}));
			bool m5got = m5.checkConsistent (m5plan, allTables);
			LogicalOpPtr n1 = m1.b->scan ("n", {"n_n_name"}, {});
			LogicalOpPtr n2 = m1.b->scan ("n", {"n_n_name"}, {});
			LogicalOpPtr m1plan = m1.b->join (n1, n2, {"n_n_name"}, {});
			bool m1got = m1.checkConsistent (m1plan, allTables);
			cout << "M5 c2 twice " << verdict (m5got) << ", M1 n twice " << verdict (m1got) << endl;
			QUNIT_IS_TRUE (!m5got);
			QUNIT_IS_TRUE (!m1got);
		}
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 10:
	{
		// a predicate applied twice (breaking change 2), with statistics and cost consistent with
		// the plan: M2's r_name = "AMERICA" at r's scan and again at the join; M4's equijoin
		// listed twice at the join
		cout << "TEST 10...predicate applied twice..." << flush;
		Fixture m2 (allTables, "M2");
		Fixture m4 (allTables, "M4");
		QUNIT_IS_TRUE (m2.ok () && m4.ok ());
		if (m2.ok () && m4.ok ()) {
			LogicalOpPtr n = m2.b->scan ("n", {"n_n_name"}, {});
			LogicalOpPtr r = m2.b->scan ("r", {"r_r_name"}, m2.preds ({0}));
			LogicalOpPtr m2plan = m2.b->join (n, r, {"n_n_name", "r_r_name"}, m2.preds ({0}));
			bool m2got = m2.checkConsistent (m2plan, allTables);
			LogicalOpPtr m4plan = m4Plan (m4, {1}, {"n_n_nationkey"}, {"s_s_name", "s_s_nationkey"}, {0, 0});
			bool m4got = m4.checkConsistent (m4plan, allTables);
			cout << "M2 " << verdict (m2got) << ", M4 " << verdict (m4got) << endl;
			QUNIT_IS_TRUE (!m2got);
			QUNIT_IS_TRUE (!m4got);
		}
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 11:
	{
		// a predicate missing, or one that is not in the query: M4 without n_name = "FRANCE";
		// M6 with M2's r_name = "AMERICA" added at its scan
		cout << "TEST 11...predicate missing or foreign..." << flush;
		Fixture m4 (allTables, "M4");
		Fixture m6 (allTables, "M6");
		Fixture m2 (allTables, "M2");
		QUNIT_IS_TRUE (m4.ok () && m6.ok () && m2.ok ());
		if (m4.ok () && m6.ok () && m2.ok ()) {
			LogicalOpPtr missing = m4Plan (m4, {});
			bool m4got = m4.checkConsistent (missing, allTables);
			LogicalOpPtr foreign = m6.b->scan ("r", {"r_r_name"}, m2.preds ({0}));
			bool m6got = m6.checkConsistent (foreign, allTables);
			cout << "M4 missing " << verdict (m4got) << ", M6 foreign " << verdict (m6got) << endl;
			QUNIT_IS_TRUE (!m4got);
			QUNIT_IS_TRUE (!m6got);
		}
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 12:
	{
		// a predicate applied where an alias it refers to is not available: E3 with
		// (l.l_commitdate < l.l_receiptdate) at o's scan.  A < divides by 3 whatever the
		// attribute, so the statistics stay finite and only the availability check catches it
		cout << "TEST 12...predicate's alias not available..." << flush;
		Fixture f (allTables, "E3");
		QUNIT_IS_TRUE (f.ok ());
		if (f.ok ()) {
			LogicalOpPtr plan = e3Plan (f, {2, 4, 5, 6}, {"l_l_orderkey", "l_l_shipmode"}, {1, 3});
			bool got = f.checkConsistent (plan, allTables);
			cout << verdict (got) << endl;
			QUNIT_IS_TRUE (!got);
		}
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 13:
	{
		// output schemas hold exactly the needed columns, in any order.  Rejected: M4's n scan
		// also outputs n_n_name; E3's o scan outputs nothing (drops o_o_orderkey); E3's root also
		// outputs l_l_orderkey.  Accepted: the correct M4 and E3, M4 with s's columns reversed,
		// and M1 with the root's columns reversed
		cout << "TEST 13...output schemas..." << flush;
		Fixture m4 (allTables, "M4");
		Fixture e3 (allTables, "E3");
		Fixture m1 (allTables, "M1");
		QUNIT_IS_TRUE (m4.ok () && e3.ok () && m1.ok ());
		if (m4.ok () && e3.ok () && m1.ok ()) {
			bool m4correct = m4.checkConsistent (m4Plan (m4), allTables);
			bool e3correct = e3.checkConsistent (e3Plan (e3), allTables);
			bool extra = m4.checkConsistent (m4Plan (m4, {1}, {"n_n_nationkey", "n_n_name"}), allTables);
			bool missing = e3.checkConsistent (e3Plan (e3, {2, 3, 4, 5, 6},
				{"l_l_orderkey", "l_l_shipmode"}, {1}, {}), allTables);
			bool rootExtra = e3.checkConsistent (e3Plan (e3, {2, 3, 4, 5, 6},
				{"l_l_orderkey", "l_l_shipmode"}, {1}, {"o_o_orderkey"}, {0},
				{"l_l_shipmode", "l_l_orderkey"}), allTables);
			bool reorderedScan = m4.checkConsistent (m4Plan (m4, {1}, {"n_n_nationkey"},
				{"s_s_nationkey", "s_s_name"}), allTables);
			bool reorderedRoot = m1.check (m1Plan (m1, false, {"r_r_name", "n_n_name"}), 155, allTables);
			cout << "correct M4 " << verdict (m4correct) << ", correct E3 " << verdict (e3correct)
				<< ", extra " << verdict (extra) << ", missing " << verdict (missing)
				<< ", root extra " << verdict (rootExtra) << ", reordered scan " << verdict (reorderedScan)
				<< ", reordered root " << verdict (reorderedRoot) << endl;
			QUNIT_IS_TRUE (m4correct);
			QUNIT_IS_TRUE (e3correct);
			QUNIT_IS_TRUE (!extra);
			QUNIT_IS_TRUE (!missing);
			QUNIT_IS_TRUE (!rootExtra);
			QUNIT_IS_TRUE (reorderedScan);
			QUNIT_IS_TRUE (reorderedRoot);
		}
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 14:
	{
		// wrong statistics.  E3 with o's scan holding the statistics of the whole table (computed
		// without its predicate), cost the sum of the stored counts: wrong tuple count.  M1 with
		// n's scan holding the un-aliased nation table's statistics, cost 155: right tuple count,
		// wrong distinct values.  E1 with its scan's predicates out of query order (statistics
		// computed in that stored order): rejected; in order: accepted
		cout << "TEST 14...statistics and predicate order..." << flush;
		Fixture e3 (allTables, "E3");
		Fixture m1 (allTables, "M1");
		Fixture e1 (allTables, "E1");
		QUNIT_IS_TRUE (e3.ok () && m1.ok () && e1.ok ());
		if (e3.ok () && m1.ok () && e1.ok ()) {
			LogicalOpPtr l = e3.b->scan ("l", {"l_l_orderkey", "l_l_shipmode"}, e3.preds ({2, 3, 4, 5, 6}));
			LogicalOpPtr o = e3.b->scanWithStats ("o", {"o_o_orderkey"}, e3.preds ({1}),
				make_shared <MyDB_Stats> (e3.b->aliased["o"]));
			LogicalOpPtr e3plan = e3.b->join (l, o, {"l_l_shipmode"}, e3.preds ({0}));
			bool tupleCount = e3.checkConsistent (e3plan, allTables);

			LogicalOpPtr n = m1.b->scanWithStats ("n", {"n_n_name"}, {}, make_shared <MyDB_Stats> (allTables["nation"]));
			LogicalOpPtr r = m1.b->scan ("r", {"r_r_name"}, {});
			LogicalOpPtr m1plan = m1.b->join (n, r, {"n_n_name", "r_r_name"}, {});
			bool distinct = m1.check (m1plan, 155, allTables);

			LogicalOpPtr outOfOrder = e1.b->scan ("l", {"l_l_comment"}, e1.preds ({2, 0, 1}));
			bool order = e1.checkConsistent (outOfOrder, allTables);
			LogicalOpPtr inOrder = e1.b->scan ("l", {"l_l_comment"}, e1.preds ({0, 1, 2}));
			bool inOrderOk = e1.checkConsistent (inOrder, allTables);

			cout << "wrong tuple count " << verdict (tupleCount) << ", wrong distinct values " << verdict (distinct)
				<< ", out of order " << verdict (order) << ", in order " << verdict (inOrderOk) << endl;
			QUNIT_IS_TRUE (!tupleCount);
			QUNIT_IS_TRUE (closeEnough (sumTupleCounts (m1plan), 155));
			QUNIT_IS_TRUE (!distinct);
			QUNIT_IS_TRUE (!order);
			QUNIT_IS_TRUE (inOrderOk);
		}
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	case 15:
	{
		// no crash, and every failure reported.  A null plan, a join with a null input, and scans
		// with null statistics, a null input table or a null output table are all rejected without
		// crashing.  M4 with three separate defects (n_name = "FRANCE" missing, n's scan also
		// outputting n_n_name, and the claimed cost off by one) prints at least three messages
		cout << "TEST 15...robustness and reporting..." << flush;
		Fixture m1 (allTables, "M1");
		Fixture m6 (allTables, "M6");
		Fixture m4 (allTables, "M4");
		QUNIT_IS_TRUE (m1.ok () && m6.ok () && m4.ok ());
		if (m1.ok () && m6.ok () && m4.ok ()) {
			bool nullPlan, nullChild, nullStats, nullInput, nullOutput, threeDefects;
			int messages;
			{
				CerrCapture quiet;
				nullPlan = m1.check (nullptr, 0, allTables);

				LogicalOpPtr n = m1.b->scan ("n", {"n_n_name"}, {});
				vector <ExprTreePtr> none;
				LogicalOpPtr halfJoin = make_shared <LogicalJoin> (n, nullptr,
					m1.b->output ("join", {"n_n_name", "r_r_name"}), none, n->getStats ());
				nullChild = m1.check (halfJoin, 155, allTables);

				MyDB_TablePtr r = m6.b->aliased["r"];
				MyDB_StatsPtr rStats = make_shared <MyDB_Stats> (r);
				nullStats = m6.check (make_shared <LogicalTableScan> (r, m6.b->output ("scan_1_r", {"r_r_name"}),
					nullptr, none), 5, allTables);
				nullInput = m6.check (make_shared <LogicalTableScan> (nullptr, m6.b->output ("scan_1_r", {"r_r_name"}),
					rStats, none), 5, allTables);
				nullOutput = m6.check (make_shared <LogicalTableScan> (r, nullptr, rStats, none), 5, allTables);
			}
			{
				CerrCapture capture;
				LogicalOpPtr plan = m4Plan (m4, {}, {"n_n_nationkey", "n_n_name"});
				threeDefects = m4.check (plan, sumTupleCounts (plan) + 1, allTables);
				messages = capture.lines ();
			}
			cout << "null plan " << verdict (nullPlan) << ", null input op " << verdict (nullChild)
				<< ", null stats " << verdict (nullStats) << ", null input table " << verdict (nullInput)
				<< ", null output table " << verdict (nullOutput) << ", three defects " << verdict (threeDefects)
				<< " with " << messages << " messages" << endl;
			QUNIT_IS_TRUE (!nullPlan);
			QUNIT_IS_TRUE (!nullChild);
			QUNIT_IS_TRUE (!nullStats);
			QUNIT_IS_TRUE (!nullInput);
			QUNIT_IS_TRUE (!nullOutput);
			QUNIT_IS_TRUE (!threeDefects);
			QUNIT_IS_TRUE (messages >= 3);
		}
	}
	FALLTHROUGH_INTENDED;
	if (runOne) break;

	default:
		break;
	}

	return qunit.errors ();
}
