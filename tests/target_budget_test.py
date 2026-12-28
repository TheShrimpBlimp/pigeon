#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
import contextlib
import importlib.util
import io
import os
from pathlib import Path
import sys
import tempfile
spec=importlib.util.spec_from_file_location("budget",Path(__file__).with_name("target_budget.py"))
b=importlib.util.module_from_spec(spec);spec.loader.exec_module(b)
assert b.spans({0:8,2:10})==[(0,10)]
assert sorted(b.spans({0:10,2:8}))==[(0,10),(2,8)]
assert sorted(b.spans({0:5,3:8,7:10,4:4}))==[(0,10),(4,4)]
linear=[(i,"r0 = r0 + 1") for i in range(11)]
overlap=linear.copy();overlap[8]=(8,"goto -8 <x: 0 >");overlap[10]=(10,"goto -8 <x: 2 >")
assert b.cost(overlap)['cost']==11
nested=linear.copy();nested[8]=(8,"goto -6 <x: 2 >");nested[10]=(10,"goto -10 <x: 0 >")
assert b.cost(nested)['cost']==32
with tempfile.TemporaryDirectory() as d,contextlib.redirect_stdout(io.StringIO()):
    dis=Path(d)/"listing";budget=Path(d)/"budget";sys.argv=["budget",str(dis),str(budget)]
    b.dis,b.budget=str(dis),str(budget)
    os.environ.pop("BUDGET_UPDATE",None)
    assert b.main()==1 # absent artifact cannot pass
    dis.touch();b.FUNCS=["f"];b.OPTIONAL={};b.functions=lambda _: {"f":overlap}
    budget.write_text("");assert b.main()==1 # every required function needs a budget
    budget.write_text("f 0\n");assert b.main()==1 # no division by zero
    budget.write_text("f 11\n");assert b.main()==0
    b.functions=lambda _: {};assert b.main()==1 # missing render cannot pass
print("Target budget PASS: multiple entries, true nesting, missing artifacts/budgets/functions and zero limits")
