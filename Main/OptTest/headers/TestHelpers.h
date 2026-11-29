#ifndef TEST_HELPERS_H
#define TEST_HELPERS_H

#include "Lexer.h"
#include "Parser.h"
#include "ParserTypes.h"
#include "MyDB_Catalog.h"
#include "MyDB_Table.h"
#include <chrono>
#include <cmath>
#include <map>
#include <memory>
#include <sstream>
#include <string>

// Helpers shared by the A7 unit tests.
//
//   loadCatalog ("myCat")             -> the map from table name to table, from the catalog
//   parseQuery ("SELECT ...")         -> a parsed statement (nullptr on a parse error)
//   Optimized (allTables, sql)        -> parses, checks, and optimizes sql; holds the plan, the
//                                        cost, the number of optimizer calls, and the time
//
// Every test constructs its own Optimized, so nothing is shared between tests.

using namespace std;

inline map <string, MyDB_TablePtr> loadCatalog (string catalogFile) {
	MyDB_CatalogPtr myCatalog = make_shared <MyDB_Catalog> (catalogFile);
	return MyDB_Table :: getAllTables (myCatalog);
}

// parses one SQL statement.  Returns nullptr (and fills in errorMessage) on a parse error
inline shared_ptr <SQLStatement> parseQuery (string sql, string &errorMessage) {
	string parseMe = sql;
	parseMe.push_back ('\0');
	yyscan_t scanner;
	LexerExtra extra { "" };
	yylex_init_extra (&extra, &scanner);
	const YY_BUFFER_STATE buffer { yy_scan_string (parseMe.data (), scanner) };
	SQLStatement *final = nullptr;
	const int parseFailed { yyparse (scanner, &final) };
	yy_delete_buffer (buffer, scanner);
	yylex_destroy (scanner);
	if (parseFailed) {
		errorMessage = extra.errorMessage;
		if (final != nullptr)
			delete final;
		return nullptr;
	}
	return shared_ptr <SQLStatement> (final);
}

inline shared_ptr <SQLStatement> parseQuery (string sql) {
	string err;
	return parseQuery (sql, err);
}

// the result of optimizing one query
struct Optimized {

	shared_ptr <SQLStatement> stmt;	// the parsed statement; nullptr if parsing failed
	string error;			// the parse or semantic error, if any
	LogicalOpPtr plan;		// the plan (nullptr if there was an error)
	double cost = -1;		// its cost
	long calls = 0;			// the number of recursive optimizer calls it took
	double seconds = 0;		// and how long

	Optimized (map <string, MyDB_TablePtr> &allTables, string sql, bool memoize = true) {
		stmt = parseQuery (sql, error);
		if (stmt == nullptr) {
			error = "parse error: " + error;
			return;
		}
		if (!stmt->isSFWQuery ()) {
			error = "not a SELECT query";
			return;
		}
		error = stmt->check (allTables);
		if (error != "")
			return;
		stmt->getQuery ().setMemoization (memoize);
		SFWQuery :: resetNumCalls ();
		auto start = chrono :: steady_clock :: now ();
		pair <LogicalOpPtr, double> res = stmt->optimizeQuery (allTables);
		auto stop = chrono :: steady_clock :: now ();
		plan = res.first;
		cost = res.second;
		calls = SFWQuery :: getNumCalls ();
		seconds = chrono :: duration <double> (stop - start).count ();
	}

	bool ok () {return error == "" && plan != nullptr;}

	// runs checkPlan () on this plan (or on another plan/cost for this query)
	bool check (map <string, MyDB_TablePtr> &allTables) {
		return ok () && stmt->checkPlan (plan, cost, allTables);
	}
	bool check (LogicalOpPtr otherPlan, double otherCost, map <string, MyDB_TablePtr> &allTables) {
		return stmt != nullptr && stmt->checkPlan (otherPlan, otherCost, allTables);
	}
};

// relative comparison of two costs
inline bool closeEnough (double a, double b, double rel = 1e-6) {
	double m = max (1.0, max (fabs (a), fabs (b)));
	return fabs (a - b) <= rel * m;
}

// every op in the plan, in pre-order
inline void collectOps (LogicalOpPtr op, vector <LogicalOpPtr> &ops) {
	if (op == nullptr)
		return;
	ops.push_back (op);
	if (op->isJoin ()) {
		collectOps (op->toJoin ()->getLeftInput (), ops);
		collectOps (op->toJoin ()->getRightInput (), ops);
	}
}

// the sum of the tuple counts of every op in the plan
inline double sumTupleCounts (LogicalOpPtr plan) {
	vector <LogicalOpPtr> ops;
	collectOps (plan, ops);
	double total = 0;
	for (auto &op : ops)
		total += op->getStats ()->getTupleCount ();
	return total;
}

// the alias a scan reads its table under, worked out from its (aliased) input schema and the
// base table's schema: the first input attribute is alias + "_" + the first base attribute
inline string scanAlias (LogicalTableScan *scan, map <string, MyDB_TablePtr> &allTables) {
	MyDB_TablePtr input = scan->getInputTable ();
	if (allTables.count (input->getName ()) == 0)
		return "";
	auto &inAtts = input->getSchema ()->getAtts ();
	auto &baseAtts = allTables[input->getName ()]->getSchema ()->getAtts ();
	if (inAtts.empty () || baseAtts.empty ())
		return "";
	string aliased = inAtts[0].first, base = baseAtts[0].first;
	if (aliased.size () <= base.size () + 1)
		return "";
	return aliased.substr (0, aliased.size () - base.size () - 1);
}

// every scan in the plan
inline vector <LogicalTableScan *> allScans (LogicalOpPtr plan) {
	vector <LogicalOpPtr> ops;
	collectOps (plan, ops);
	vector <LogicalTableScan *> res;
	for (auto &op : ops)
		if (op->isTableScan ())
			res.push_back (op->toTableScan ());
	return res;
}

// the scan of the given alias (nullptr if there is none)
inline LogicalTableScan *findScan (LogicalOpPtr plan, string alias, map <string, MyDB_TablePtr> &allTables) {
	for (auto s : allScans (plan))
		if (scanAlias (s, allTables) == alias)
			return s;
	return nullptr;
}

// the attribute names of a table's schema, in order
inline vector <string> attNames (MyDB_TablePtr table) {
	vector <string> res;
	for (auto &a : table->getSchema ()->getAtts ())
		res.push_back (a.first);
	return res;
}

// the predicates, as strings, in order
inline vector <string> predStrings (vector <ExprTreePtr> &preds) {
	vector <string> res;
	for (auto &p : preds)
		res.push_back (p->toString ());
	return res;
}

// whether two plans are the same op for op: the same kind of op at every position, with the same
// output table name, output schema (attribute names, in order), tuple count, and predicates (as
// strings, in order); a scan also reads the same input table.  On a mismatch, why says where
inline bool samePlan (LogicalOpPtr a, LogicalOpPtr b, string &why) {
	if (a == nullptr || b == nullptr) {
		if (a != b)
			why = "one plan is missing an op";
		return a == b;
	}
	string where = a->getOutputTable ()->getName ();
	if (where != b->getOutputTable ()->getName ()) {
		why = "op " + where + " vs op " + b->getOutputTable ()->getName ();
		return false;
	}
	if (a->isJoin () != b->isJoin () || a->isTableScan () != b->isTableScan ()) {
		why = where + ": different kinds of op";
		return false;
	}
	if (attNames (a->getOutputTable ()) != attNames (b->getOutputTable ())) {
		why = where + ": different output schemas";
		return false;
	}
	if (!closeEnough (a->getStats ()->getTupleCount (), b->getStats ()->getTupleCount (), 1e-6)) {
		why = where + ": different tuple counts";
		return false;
	}
	if (a->isTableScan ()) {
		LogicalTableScan *sa = a->toTableScan (), *sb = b->toTableScan ();
		if (sa->getInputTableName () != sb->getInputTableName ()) {
			why = where + ": different input tables";
			return false;
		}
		if (predStrings (sa->getPredicates ()) != predStrings (sb->getPredicates ())) {
			why = where + ": different predicates";
			return false;
		}
		return true;
	}
	LogicalJoin *ja = a->toJoin (), *jb = b->toJoin ();
	if (predStrings (ja->getPredicates ()) != predStrings (jb->getPredicates ())) {
		why = where + ": different predicates";
		return false;
	}
	return samePlan (ja->getLeftInput (), jb->getLeftInput (), why) &&
		samePlan (ja->getRightInput (), jb->getRightInput (), why);
}

// builds plans by hand, for testing checkPlan.  Constructed from a query's (table, alias) pairs;
// every op's statistics are computed with MyDB_Stats from the op's (stored) inputs and its
// predicates in the order given, so a plan built here is consistent with itself, and only the
// defect a test puts in it is wrong.  Output schemas are built from attribute names, with the
// types taken from the aliased tables (or, failing that, the base tables); a name found in
// neither is left out
struct PlanBuilder {

	map <string, MyDB_TablePtr> &allTables;
	map <string, MyDB_TablePtr> aliased;	// alias -> aliased copy of its base table

	PlanBuilder (map <string, MyDB_TablePtr> &allTables, vector <pair <string, string>> tables) :
		allTables (allTables) {
		for (auto &t : tables)
			aliased[t.second] = allTables[t.first]->alias (t.second);
	}

	MyDB_SchemaPtr schema (vector <string> atts) {
		MyDB_SchemaPtr res = make_shared <MyDB_Schema> ();
		for (auto &name : atts) {
			bool found = false;
			for (auto *tables : {&aliased, &allTables}) {
				for (auto &t : *tables) {
					for (auto &att : t.second->getSchema ()->getAtts ())
						if (att.first == name) {
							res->appendAtt (att);
							found = true;
							break;
						}
					if (found) break;
				}
				if (found) break;
			}
		}
		return res;
	}

	MyDB_TablePtr output (string name, vector <string> atts) {
		return make_shared <MyDB_Table> (name, name + ".bin", schema (atts));
	}

	// a scan of any input table, with the given statistics
	LogicalOpPtr scanOf (MyDB_TablePtr input, string name, vector <string> atts, vector <ExprTreePtr> preds,
		MyDB_StatsPtr stats) {
		return make_shared <LogicalTableScan> (input, output (name, atts), stats, preds);
	}

	// a scan of any input table, with statistics computed from statsFrom and the predicates
	LogicalOpPtr scanOf (MyDB_TablePtr input, MyDB_TablePtr statsFrom, string name, vector <string> atts,
		vector <ExprTreePtr> preds) {
		vector <ExprTreePtr> copy = preds;
		return scanOf (input, name, atts, preds, make_shared <MyDB_Stats> (statsFrom)->costSelection (copy));
	}

	// a correct scan of the given alias
	LogicalOpPtr scan (string alias, vector <string> atts, vector <ExprTreePtr> preds) {
		return scanOf (aliased[alias], aliased[alias], scanName (alias), atts, preds);
	}

	// a scan of the given alias, with the given statistics
	LogicalOpPtr scanWithStats (string alias, vector <string> atts, vector <ExprTreePtr> preds, MyDB_StatsPtr stats) {
		return scanOf (aliased[alias], scanName (alias), atts, preds, stats);
	}

	// a join, with statistics computed from its children's stored statistics and the predicates
	LogicalOpPtr join (LogicalOpPtr left, LogicalOpPtr right, vector <string> atts, vector <ExprTreePtr> preds,
		string name = "join") {
		vector <ExprTreePtr> copy = preds;
		MyDB_StatsPtr stats = left->getStats ()->costJoin (copy, right->getStats ());
		return make_shared <LogicalJoin> (left, right, output (name, atts), preds, stats);
	}

	static string scanName (string alias) {
		return "scan_" + to_string (alias.size ()) + "_" + alias;
	}
};

// captures everything written to cerr while it exists (keep its scope to the checkPlan call,
// since QUnit reports to cerr too)
struct CerrCapture {
	ostringstream buf;
	streambuf *old;
	CerrCapture () {old = cerr.rdbuf (buf.rdbuf ());}
	~CerrCapture () {cerr.rdbuf (old);}

	// the number of lines that start with the given prefix
	int lines (string prefix = "checkPlan:") {
		istringstream in (buf.str ());
		string line;
		int n = 0;
		while (getline (in, line))
			if (line.compare (0, prefix.size (), prefix) == 0)
				n++;
		return n;
	}
};

#endif
