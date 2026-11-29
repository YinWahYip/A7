#ifndef PLAN_CHECKER_CC
#define PLAN_CHECKER_CC

#include "ParserTypes.h"
#include <cmath>
#include <iomanip>
#include <map>
#include <memory>
#include <set>
#include <sstream>

// The plan checker (Stage 2).  Your code goes in this file.  The contract is in
// headers/SFWQuery.h, above the declaration of checkPlan ().  Print a message for every
// violation you find, and return true only if there were none.
//
// The checker works in two passes over the plan:
//
//   pass 1 (bottom up) builds a mirror of the plan (a tree of CheckNodes).  On the way it
//     matches every scan to a (table, alias) pair of the FROM clause, counts the scans of
//     each alias, counts every predicate (by its string form), checks that every op lists its
//     predicates in the relative order of getAllPredicates (), checks that every alias a
//     predicate refers to is covered by the op that applies it, and recomputes every op's
//     statistics with MyDB_Stats and compares them with the statistics the op holds
//
//   pass 2 (top down) checks that every op's output schema holds exactly the attributes
//     needed above it: the root needs the attributes of SELECT and GROUP BY; a join hands
//     each child the attributes needed above the join, plus those its own predicates use,
//     that belong to the aliases on that child's side
//
// and then compares the scan counts, the predicate counts, and the recomputed total cost.
//
// A scan that matches no (table, alias) pair is reported and left unidentified; every check
// that would need to know its table (its statistics, the statistics of the ops above it, the
// total cost, and the schema and predicate checks that need the aliases below an op) is
// skipped for it and for the ops above it.  Everything else is still checked, so every
// violation is reported.  Messages go to cerr, one per line.

namespace {

// absolute tolerance for comparing tuple counts, distinct-value counts and the cost
const double TOLERANCE = 0.0001;

bool closeTo (double a, double b) {
	return a == b || fabs (a - b) <= TOLERANCE;
}

string num (double d) {
	ostringstream out;
	out << setprecision (12) << d;
	return out.str ();
}

// collects the plan name ([alias]_[attributeName]) of every attribute in the expression
void collectAtts (ExprTreePtr expr, set <string> &atts) {
	if (expr == nullptr)
		return;
	if (expr->isId ()) {
		atts.insert (expr->getId ());
		return;
	}
	for (ExprTreePtr c : {expr->getLHS (), expr->getRHS (), expr->getChild ()})
		collectAtts (c, atts);
}

// collects every alias the expression refers to
void collectAliases (ExprTreePtr expr, set <string> &aliases) {
	if (expr == nullptr)
		return;
	if (expr->isId ()) {
		aliases.insert (expr->getTable ());
		return;
	}
	for (ExprTreePtr c : {expr->getLHS (), expr->getRHS (), expr->getChild ()})
		collectAliases (c, aliases);
}

string typeString (MyDB_AttTypePtr t) {
	return t == nullptr ? "<no type>" : t->toString ();
}

// the complete schemas are the same: the same column names and types (by toString ()), in order
bool sameSchema (MyDB_SchemaPtr a, MyDB_SchemaPtr b) {
	if (a == nullptr || b == nullptr)
		return false;
	auto &aAtts = a->getAtts ();
	auto &bAtts = b->getAtts ();
	if (aAtts.size () != bAtts.size ())
		return false;
	for (size_t i = 0; i < aAtts.size (); i++)
		if (aAtts[i].first != bAtts[i].first || typeString (aAtts[i].second) != typeString (bAtts[i].second))
			return false;
	return true;
}

string schemaString (MyDB_SchemaPtr s) {
	if (s == nullptr)
		return "<no schema>";
	string res = "[";
	bool first = true;
	for (auto &a : s->getAtts ()) {
		res += (first ? "" : ", ") + a.first + ":" + typeString (a.second);
		first = false;
	}
	return res + "]";
}

string setString (set <string> &s) {
	string res = "{";
	bool first = true;
	for (auto &a : s) {
		res += (first ? "" : ", ") + a;
		first = false;
	}
	return res + "}";
}

// one op of the plan, as pass 1 found it
struct CheckNode {
	LogicalOpPtr op;			// nullptr if the op was missing (or a repeat on a cycle)
	string desc;				// for messages: "scan scan_1_o", "join join_1_l_1_o"
	set <string> aliases;			// the identified aliases this op covers
	bool unknown = false;			// some scan below (or this op) could not be identified
	MyDB_StatsPtr stats;			// the recomputed statistics; nullptr if they could not be
	double cost = 0;			// the recomputed tuple counts, summed over this subtree
	vector <ExprTreePtr> preds;		// the op's (non-null) predicates
	unique_ptr <CheckNode> left, right;	// a join's inputs
};

class Checker {

public:

	Checker (vector <pair <string, string>> &tables, vector <ExprTreePtr> queryPreds,
		map <string, MyDB_TablePtr> &allTables) {

		// T: the expected aliased table for every (table, alias) pair in FROM
		for (auto &t : tables) {
			auto found = allTables.find (t.first);
			if (found == allTables.end () || found->second == nullptr) {
				fail ("FROM clause: table " + t.first + " (alias " + t.second + ") is not in the catalog");
				continue;
			}
			expected[t.second] = found->second->alias (t.second);
			expectedName[t.second] = t.first;
			scanCount[t.second] = 0;
			for (auto &att : expected[t.second]->getSchema ()->getAtts ())
				columns[att.first] = make_pair (t.second, typeString (att.second));
		}

		// C: the query's predicates, as strings, in order, and how often each appears
		for (auto &p : queryPreds) {
			string s = p->toString ();
			queryOrder.push_back (s);
			queryCount[s]++;
		}
	}

	void fail (string msg) {
		ok = false;
		cerr << "checkPlan: " << msg << "\n";
	}

	void note (string msg) {
		cerr << "checkPlan: " << msg << "\n";
	}

	// pass 1
	unique_ptr <CheckNode> build (LogicalOpPtr op, string where) {

		unique_ptr <CheckNode> node (new CheckNode ());

		if (op == nullptr) {
			fail (where + ": the op is missing (null)");
			node->unknown = true;
			return node;
		}
		if (onPath.count (op.get ()) > 0) {
			fail (where + ": the plan has a cycle (an op is its own input)");
			node->unknown = true;
			return node;
		}
		onPath.insert (op.get ());
		node->op = op;

		MyDB_TablePtr out = op->getOutputTable ();
		string outName = out == nullptr ? "<no output table>" : out->getName ();

		if (op->isTableScan () && op->toTableScan () != nullptr) {
			node->desc = "scan " + outName;
			LogicalTableScan *scan = op->toTableScan ();
			bool nullPred = collectPreds (node.get (), scan->getPredicates ());
			identifyScan (node.get (), scan);

			if (!node->unknown) {
				checkAvailable (node.get ());
				if (!nullPred) {
					vector <ExprTreePtr> preds = node->preds;
					string alias = *node->aliases.begin ();
					node->stats = make_shared <MyDB_Stats> (expected[alias])->costSelection (preds);
					node->cost = node->stats->getTupleCount ();
				}
			}

		} else if (op->isJoin () && op->toJoin () != nullptr) {
			node->desc = "join " + outName;
			LogicalJoin *join = op->toJoin ();
			node->left = build (join->getLeftInput (), node->desc + ", left input");
			node->right = build (join->getRightInput (), node->desc + ", right input");
			node->unknown = node->left->unknown || node->right->unknown;
			node->aliases = node->left->aliases;
			node->aliases.insert (node->right->aliases.begin (), node->right->aliases.end ());
			bool nullPred = collectPreds (node.get (), join->getPredicates ());
			checkAvailable (node.get ());

			if (!nullPred && node->left->stats != nullptr && node->right->stats != nullptr) {
				vector <ExprTreePtr> preds = node->preds;
				node->stats = node->left->stats->costJoin (preds, node->right->stats);
				node->cost = node->left->cost + node->right->cost + node->stats->getTupleCount ();
			}

		} else {
			node->desc = "op " + outName;
			fail (node->desc + ": neither a table scan nor a join");
			node->unknown = true;
		}

		if (node->stats != nullptr)
			compareStats (node.get ());

		onPath.erase (op.get ());
		return node;
	}

	// pass 2: the op's output schema holds exactly the attributes in required
	void checkSchema (CheckNode *node, set <string> required) {

		if (node == nullptr || node->op == nullptr)
			return;

		MyDB_TablePtr out = node->op->getOutputTable ();
		if (out == nullptr)
			fail (node->desc + ": has no output table");
		else if (out->getSchema () == nullptr)
			fail (node->desc + ": its output table has no schema");
		else
			checkColumns (node, out->getSchema (), required);

		if (node->left == nullptr || node->right == nullptr)
			return;

		// the attributes needed above this join, plus those its predicates use, split by side
		set <string> needed = required;
		for (auto &p : node->preds)
			collectAtts (p, needed);
		set <string> leftNeeds, rightNeeds;
		for (auto &att : needed) {
			auto found = columns.find (att);
			if (found == columns.end ())
				continue;
			if (node->left->aliases.count (found->second.first) > 0)
				leftNeeds.insert (att);
			if (node->right->aliases.count (found->second.first) > 0)
				rightNeeds.insert (att);
		}
		checkSchema (node->left.get (), leftNeeds);
		checkSchema (node->right.get (), rightNeeds);
	}

	// after both passes: scan counts, predicate counts, and the cost
	void finish (CheckNode *root, double claimedCost) {

		for (auto &c : scanCount) {
			string what = "table " + expectedName[c.first] + " under alias " + c.first;
			if (c.second == 0)
				fail (what + " is never scanned");
			else if (c.second > 1)
				fail (what + " is scanned " + to_string (c.second) + " times (expected once)");
		}

		set <string> allPreds;
		for (auto &p : queryCount)
			allPreds.insert (p.first);
		for (auto &p : planCount)
			allPreds.insert (p.first);
		for (auto &p : allPreds) {
			int inQuery = queryCount.count (p) ? queryCount[p] : 0;
			int inPlan = planCount.count (p) ? planCount[p] : 0;
			if (inQuery != inPlan)
				fail ("predicate " + p + " appears " + to_string (inQuery) + " time(s) in the query but is applied " +
					to_string (inPlan) + " time(s) in the plan");
		}

		if (root != nullptr && root->stats != nullptr) {
			if (!closeTo (root->cost, claimedCost))
				fail ("claimed cost " + num (claimedCost) + " is not the sum of the tuple counts of the plan's ops, " +
					num (root->cost));
		} else {
			note ("the claimed cost was not checked: the plan's statistics could not be recomputed");
		}
	}

	bool ok = true;

private:

	// alias -> its aliased catalog table, and its table name, and how many scans read it
	map <string, MyDB_TablePtr> expected;
	map <string, string> expectedName;
	map <string, int> scanCount;

	// every column of every aliased table: name -> (alias, type)
	map <string, pair <string, string>> columns;

	// the query's predicates, in order, and how often each appears; how often the plan applies each
	vector <string> queryOrder;
	map <string, int> queryCount;
	map <string, int> planCount;

	// the ops on the path from the root to the op being built (to detect a cycle)
	set <LogicalOp *> onPath;

	// records the op's predicates: counts them, and checks their relative order.  Returns true
	// if one of them is null
	bool collectPreds (CheckNode *node, vector <ExprTreePtr> &preds) {
		bool nullPred = false;
		for (auto &p : preds) {
			if (p == nullptr) {
				fail (node->desc + ": has a null predicate");
				nullPred = true;
			} else {
				node->preds.push_back (p);
				planCount[p->toString ()]++;
			}
		}
		checkOrder (node);
		return nullPred;
	}

	// the op's predicates must be a subsequence of getAllPredicates ().  A predicate that is not
	// in the query, or an occurrence beyond the number of times it is in the query, is left to
	// the predicate counts
	void checkOrder (CheckNode *node) {
		map <string, int> seen;
		int pos = -1;
		for (auto &p : node->preds) {
			string s = p->toString ();
			seen[s]++;
			if (queryCount.count (s) == 0 || seen[s] > queryCount[s])
				continue;
			int next = -1;
			for (int j = pos + 1; j < (int) queryOrder.size (); j++)
				if (queryOrder[j] == s) {
					next = j;
					break;
				}
			if (next == -1)
				fail (node->desc + ": predicate " + s + " is out of order (the op's predicates must keep the " +
					"relative order of the query's predicates)");
			else
				pos = next;
		}
	}

	// matches a scan's input table against the expected (table, alias) pairs: the same base table
	// name, and the same complete schema
	void identifyScan (CheckNode *node, LogicalTableScan *scan) {
		MyDB_TablePtr input = scan->getInputTable ();
		if (input == nullptr) {
			fail (node->desc + ": has no input table");
			node->unknown = true;
			return;
		}
		for (auto &e : expected) {
			if (input->getName () == expectedName[e.first] && sameSchema (input->getSchema (), e.second->getSchema ())) {
				node->aliases.insert (e.first);
				scanCount[e.first]++;
				return;
			}
		}
		string why = "";
		for (auto &e : expected)
			if (input->getName () == expectedName[e.first])
				why = " (table " + input->getName () + " is in FROM, but under no alias does it have this schema: " +
					"is the input un-aliased, or aliased wrongly?)";
		fail (node->desc + ": input table " + input->getName () + " with schema " + schemaString (input->getSchema ()) +
			" matches no (table, alias) pair of the FROM clause" + why);
		node->unknown = true;
	}

	// every alias each predicate refers to is covered by the op.  Skipped below an unidentified
	// scan, unless the predicate is covered anyway
	void checkAvailable (CheckNode *node) {
		for (auto &p : node->preds) {
			set <string> refs;
			collectAliases (p, refs);
			set <string> missing;
			for (auto &a : refs)
				if (node->aliases.count (a) == 0)
					missing.insert (a);
			if (!missing.empty () && !node->unknown)
				fail (node->desc + ": applies predicate " + p->toString () + ", but its inputs do not contain alias(es) " +
					setString (missing));
		}
	}

	// the op's statistics are the recomputed ones: the tuple count and every output column's
	// number of distinct values
	void compareStats (CheckNode *node) {
		MyDB_StatsPtr claimed = node->op->getStats ();
		if (claimed == nullptr) {
			fail (node->desc + ": has no statistics");
			return;
		}
		if (!closeTo (claimed->getTupleCount (), node->stats->getTupleCount ()))
			fail (node->desc + ": tuple count is " + num (claimed->getTupleCount ()) + ", expected " +
				num (node->stats->getTupleCount ()));
		MyDB_TablePtr out = node->op->getOutputTable ();
		if (out == nullptr || out->getSchema () == nullptr)
			return;
		for (auto &att : out->getSchema ()->getAtts ()) {
			double got = claimed->getAttVals (att.first), want = node->stats->getAttVals (att.first);
			if (!closeTo (got, want))
				fail (node->desc + ": distinct values of " + att.first + " is " + num (got) + ", expected " + num (want));
		}
	}

	// the schema holds exactly the required columns, each once, with the catalog's types, in
	// any order.  Columns whose origin depends on an unidentified scan below are not judged
	void checkColumns (CheckNode *node, MyDB_SchemaPtr schema, set <string> &required) {
		map <string, int> present;
		for (auto &att : schema->getAtts ()) {
			string name = att.first;
			if (++present[name] == 2)
				fail (node->desc + ": output column " + name + " appears more than once");
			if (present[name] > 1)
				continue;
			auto found = columns.find (name);
			if (found == columns.end ()) {
				if (!node->unknown)
					fail (node->desc + ": output column " + name + " is not an attribute of any (aliased) FROM table");
				continue;
			}
			if (node->aliases.count (found->second.first) == 0) {
				if (!node->unknown)
					fail (node->desc + ": output column " + name + " belongs to alias " + found->second.first +
						", which this op's inputs do not contain");
				continue;
			}
			if (typeString (att.second) != found->second.second)
				fail (node->desc + ": output column " + name + " has type " + typeString (att.second) + ", expected " +
					found->second.second);
			if (required.count (name) == 0)
				fail (node->desc + ": output column " + name + " is not needed above this op");
		}
		for (auto &name : required) {
			if (present.count (name) > 0)
				continue;
			auto found = columns.find (name);
			bool coveredHere = found != columns.end () && node->aliases.count (found->second.first) > 0;
			if (coveredHere || !node->unknown)
				fail (node->desc + ": output is missing column " + name + ", which is needed above this op");
		}
	}
};

}

bool SFWQuery :: checkPlan (LogicalOpPtr plan, double claimedCost, map <string, MyDB_TablePtr> &allTables) {

	Checker checker (tablesToProcess, getAllPredicates (), allTables);

	try {
		unique_ptr <CheckNode> root = checker.build (plan, "the plan");

		// A: the root produces exactly the attributes of SELECT and GROUP BY
		set <string> rootNeeds;
		for (auto &e : valuesToSelect)
			collectAtts (e, rootNeeds);
		for (auto &e : groupingClauses)
			collectAtts (e, rootNeeds);
		checker.checkSchema (root.get (), rootNeeds);

		checker.finish (root.get (), claimedCost);
	} catch (exception &e) {
		checker.fail (string ("checking stopped early: ") + e.what ());
	} catch (...) {
		checker.fail ("checking stopped early");
	}

	return checker.ok;
}

#endif
