/*
 * cogfs_enhanced - Enhanced Cognitive File Server
 * Exposes AtomSpace operations via 9P protocol with pattern matching
 * New 9front feature: Pattern-based knowledge queries via file interface
 */

#include <u.h>
#include <libc.h>
#include <fcall.h>
#include <thread.h>
#include <9p.h>
#include <plan9cog.h>

enum {
	Qroot,
	Qatoms,
	Qatomctl,
	Qpln,
	Qplnctl,
	Qecan,
	Qecanctl,
	Qpattern,
	Qpatternctl,  /* NEW: Pattern control */
	Qquery,       /* NEW: Query interface */
	Qinfer,       /* NEW: Inference results */
	Qstats,
	Qctl,
	Qmax,
};

typedef struct Aux Aux;
struct Aux {
	int qid;
	char *query;      /* Current query string */
	Atom **results;   /* Query results */
	int nresults;     /* Number of results */
};

typedef struct PatternMatch PatternMatch;
struct PatternMatch {
	int type;         /* Atom type to match (-1 for any) */
	char *name;       /* Name pattern (nil for any) */
	float minstrength;/* Minimum truth strength */
	float minconf;    /* Minimum confidence */
	short minsti;     /* Minimum STI */
};

Plan9Cog *cogctx;
PatternMatch currentpattern;

/* Pattern predicate for atomquery */
static int
patternpred(Atom *a, void *arg)
{
	PatternMatch *p = arg;
	
	if(p->type >= 0 && a->type != p->type)
		return 0;
	if(p->name != nil && a->name != nil){
		if(strstr(a->name, p->name) == nil)
			return 0;
	}
	if(a->tv.strength < p->minstrength)
		return 0;
	if(a->tv.confidence < p->minconf)
		return 0;
	if(a->av.sti < p->minsti)
		return 0;
	
	return 1;
}

/* Parse pattern from control string */
static int
parsepattern(char *s, PatternMatch *p)
{
	char *tok, *val;
	
	/* Reset pattern */
	p->type = -1;
	p->name = nil;
	p->minstrength = 0.0;
	p->minconf = 0.0;
	p->minsti = 0;
	
	/* Parse key=value pairs */
	while((tok = strtok(s, " \t\n")) != nil){
		s = nil;
		val = strchr(tok, '=');
		if(val == nil)
			continue;
		*val++ = '\0';
		
		if(strcmp(tok, "type") == 0)
			p->type = atoi(val);
		else if(strcmp(tok, "name") == 0)
			p->name = strdup(val);
		else if(strcmp(tok, "strength") == 0)
			p->minstrength = atof(val);
		else if(strcmp(tok, "confidence") == 0)
			p->minconf = atof(val);
		else if(strcmp(tok, "sti") == 0)
			p->minsti = atoi(val);
	}
	
	return 0;
}

/* Format atom for output */
static int
formatatom(Atom *a, char *buf, int nbuf)
{
	return snprint(buf, nbuf,
		"id=%lud type=%d name=%s strength=%.3f conf=%.3f sti=%d lti=%d\n",
		a->id, a->type, a->name ? a->name : "(nil)",
		a->tv.strength, a->tv.confidence,
		a->av.sti, a->av.lti);
}

static void
fsread(Req *r)
{
	Aux *aux;
	char buf[8192];
	char *p, *e;
	CogInfo info;
	Atom **atoms;
	int i, n;
	
	aux = r->fid->file->aux;
	
	switch(aux->qid){
	case Qroot:
		/* Directory listing handled by lib9p */
		respond(r, nil);
		break;
		
	case Qstats:
		coginfo(cogctx, &info);
		snprint(buf, sizeof(buf),
			"version: %s\n"
			"uptime: %ld\n"
			"atoms: %ld\n"
			"rules: %ld\n"
			"inferences: %ld\n"
			"memory: %ld\n"
			"focus_size: %d\n",
			info.version, info.uptime, info.natoms,
			info.nrules, info.ninferences, info.cogmem,
			cogctx->ecan ? cogctx->ecan->focussize : 0);
		readstr(r, buf);
		respond(r, nil);
		break;
		
	case Qatoms:
		/* List all atoms with details */
		p = buf;
		e = buf + sizeof(buf);
		p = seprint(p, e, "# Total atoms: %ld\n", 
			cogctx->atomspace->natoms);
		
		for(i = 0; i < cogctx->atomspace->natoms && p < e - 256; i++){
			Atom *a = cogctx->atomspace->atoms[i];
			if(a != nil)
				p += formatatom(a, p, e - p);
		}
		readstr(r, buf);
		respond(r, nil);
		break;
		
	case Qpattern:
		/* Show current pattern */
		snprint(buf, sizeof(buf),
			"type=%d name=%s strength>=%.3f conf>=%.3f sti>=%d\n",
			currentpattern.type,
			currentpattern.name ? currentpattern.name : "*",
			currentpattern.minstrength,
			currentpattern.minconf,
			currentpattern.minsti);
		readstr(r, buf);
		respond(r, nil);
		break;
		
	case Qquery:
		/* Execute pattern query and return results */
		atoms = atomquery(cogctx->atomspace, patternpred, 
			&currentpattern, &n);
		
		p = buf;
		e = buf + sizeof(buf);
		p = seprint(p, e, "# Query results: %d atoms\n", n);
		
		for(i = 0; i < n && p < e - 256; i++){
			p += formatatom(atoms[i], p, e - p);
		}
		
		if(atoms)
			free(atoms);
		
		readstr(r, buf);
		respond(r, nil);
		break;
		
	case Qinfer:
		/* Show inference results */
		snprint(buf, sizeof(buf),
			"# PLN Inference Status\n"
			"rules_applied: %ld\n"
			"conclusions: %ld\n"
			"pending: %d\n",
			cogctx->pln ? cogctx->pln->rulesapplied : 0,
			cogctx->pln ? cogctx->pln->conclusions : 0,
			0);
		readstr(r, buf);
		respond(r, nil);
		break;
		
	case Qecan:
		/* Show ECAN focus */
		p = buf;
		e = buf + sizeof(buf);
		p = seprint(p, e, "# ECAN Attentional Focus\n");
		
		if(cogctx->ecan && cogctx->ecan->focus){
			for(i = 0; i < cogctx->ecan->focussize && p < e - 256; i++){
				Atom *a = cogctx->ecan->focus[i];
				if(a != nil)
					p += formatatom(a, p, e - p);
			}
		}
		readstr(r, buf);
		respond(r, nil);
		break;
		
	default:
		respond(r, "not implemented");
		break;
	}
}

static void
fswrite(Req *r)
{
	Aux *aux;
	char *cmd;
	char buf[1024];
	int n;
	Atom *a;
	
	aux = r->fid->file->aux;
	n = r->ifcall.count;
	if(n >= sizeof(buf))
		n = sizeof(buf) - 1;
	memmove(buf, r->ifcall.data, n);
	buf[n] = '\0';
	cmd = buf;
	
	switch(aux->qid){
	case Qatomctl:
		/* Atom control operations */
		if(strncmp(cmd, "create ", 7) == 0){
			/* create <type> <name> */
			char *type_s = cmd + 7;
			char *name = strchr(type_s, ' ');
			if(name){
				*name++ = '\0';
				a = atomcreate(cogctx->atomspace, atoi(type_s), name);
				if(a == nil){
					respond(r, "create failed");
					return;
				}
			}
			r->ofcall.count = r->ifcall.count;
			respond(r, nil);
		} else if(strncmp(cmd, "delete ", 7) == 0){
			/* delete <id> */
			ulong id = strtoul(cmd + 7, nil, 10);
			if(atomdelete(cogctx->atomspace, id) < 0){
				respond(r, "delete failed");
				return;
			}
			r->ofcall.count = r->ifcall.count;
			respond(r, nil);
		} else {
			respond(r, "unknown command");
		}
		break;
		
	case Qpatternctl:
		/* Set pattern for queries */
		parsepattern(cmd, &currentpattern);
		r->ofcall.count = r->ifcall.count;
		respond(r, nil);
		break;
		
	case Qplnctl:
		/* PLN control operations */
		if(strncmp(cmd, "infer", 5) == 0){
			/* Trigger inference */
			if(cogctx->pln)
				plnforward(cogctx->pln, cogctx->atomspace, 10);
			r->ofcall.count = r->ifcall.count;
			respond(r, nil);
		} else {
			respond(r, "unknown command");
		}
		break;
		
	case Qecanctl:
		/* ECAN control operations */
		if(strncmp(cmd, "update", 6) == 0){
			/* Update attention allocation */
			if(cogctx->ecan)
				ecanupdate(cogctx->ecan, cogctx->atomspace);
			r->ofcall.count = r->ifcall.count;
			respond(r, nil);
		} else if(strncmp(cmd, "spread ", 7) == 0){
			/* Spread attention from atom */
			ulong id = strtoul(cmd + 7, nil, 10);
			a = atomfind(cogctx->atomspace, id);
			if(a && cogctx->ecan)
				ecanspread(cogctx->ecan, cogctx->atomspace, a);
			r->ofcall.count = r->ifcall.count;
			respond(r, nil);
		} else {
			respond(r, "unknown command");
		}
		break;
		
	case Qctl:
		/* General control */
		if(strncmp(cmd, "reset", 5) == 0){
			/* Reset cognitive system */
			atomspacefree(cogctx->atomspace);
			cogctx->atomspace = atomspacecreate();
			r->ofcall.count = r->ifcall.count;
			respond(r, nil);
		} else {
			respond(r, "unknown command");
		}
		break;
		
	default:
		respond(r, "not implemented");
		break;
	}
}

static void
fsopen(Req *r)
{
	respond(r, nil);
}

static void
fscreate(Req *r)
{
	respond(r, "not supported");
}

static void
fsremove(Req *r)
{
	respond(r, "not supported");
}

Srv cogfs = {
	.read = fsread,
	.write = fswrite,
	.open = fsopen,
	.create = fscreate,
	.remove = fsremove,
};

static void
createfiles(File *root)
{
	Aux *aux;
	File *f;
	
	/* atoms file */
	aux = mallocz(sizeof(Aux), 1);
	aux->qid = Qatoms;
	f = createfile(root, "atoms", nil, 0444, aux);
	
	/* atomctl file */
	aux = mallocz(sizeof(Aux), 1);
	aux->qid = Qatomctl;
	f = createfile(root, "atomctl", nil, 0666, aux);
	
	/* pln file */
	aux = mallocz(sizeof(Aux), 1);
	aux->qid = Qpln;
	f = createfile(root, "pln", nil, 0444, aux);
	
	/* plnctl file */
	aux = mallocz(sizeof(Aux), 1);
	aux->qid = Qplnctl;
	f = createfile(root, "plnctl", nil, 0666, aux);
	
	/* ecan file */
	aux = mallocz(sizeof(Aux), 1);
	aux->qid = Qecan;
	f = createfile(root, "ecan", nil, 0444, aux);
	
	/* ecanctl file */
	aux = mallocz(sizeof(Aux), 1);
	aux->qid = Qecanctl;
	f = createfile(root, "ecanctl", nil, 0666, aux);
	
	/* pattern file - shows current pattern */
	aux = mallocz(sizeof(Aux), 1);
	aux->qid = Qpattern;
	f = createfile(root, "pattern", nil, 0444, aux);
	
	/* patternctl file - set query pattern */
	aux = mallocz(sizeof(Aux), 1);
	aux->qid = Qpatternctl;
	f = createfile(root, "patternctl", nil, 0666, aux);
	
	/* query file - execute pattern query */
	aux = mallocz(sizeof(Aux), 1);
	aux->qid = Qquery;
	f = createfile(root, "query", nil, 0444, aux);
	
	/* infer file - show inference results */
	aux = mallocz(sizeof(Aux), 1);
	aux->qid = Qinfer;
	f = createfile(root, "infer", nil, 0444, aux);
	
	/* stats file */
	aux = mallocz(sizeof(Aux), 1);
	aux->qid = Qstats;
	f = createfile(root, "stats", nil, 0444, aux);
	
	/* ctl file */
	aux = mallocz(sizeof(Aux), 1);
	aux->qid = Qctl;
	f = createfile(root, "ctl", nil, 0666, aux);
}

void
usage(void)
{
	fprint(2, "usage: cogfs [-m mtpt] [-s srvname]\n");
	exits("usage");
}

void
threadmain(int argc, char **argv)
{
	char *mtpt, *srvname;
	
	mtpt = "/mnt/cog";
	srvname = nil;
	
	ARGBEGIN{
	case 'm':
		mtpt = EARGF(usage());
		break;
	case 's':
		srvname = EARGF(usage());
		break;
	default:
		usage();
	}ARGEND
	
	/* Initialize pattern */
	memset(&currentpattern, 0, sizeof(currentpattern));
	currentpattern.type = -1;
	
	/* Initialize Plan9Cog */
	cogctx = plan9coginit();
	if(cogctx == nil)
		sysfatal("plan9coginit: %r");
	
	/* Create file tree */
	cogfs.tree = alloctree(nil, nil, DMDIR|0555, nil);
	createfiles(cogfs.tree->root);
	
	/* Start 9P service */
	threadpostmountsrv(&cogfs, srvname, mtpt, MREPL);
	
	threadexits(nil);
}
